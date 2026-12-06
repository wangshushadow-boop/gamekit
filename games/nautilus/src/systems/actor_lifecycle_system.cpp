#include "nautilus/systems/actor_lifecycle_system.hpp"
#include "gamekit/character/template_loader.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>
#include <utility>
#include <yaml-cpp/yaml.h>
namespace nautilus {
namespace ch=gamekit::character;
namespace inv=gamekit::inventory;
namespace {
constexpr const char* kinds[]={"player","rabbit","beast"};
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
void ActorLifecycleSystem::register_templates(const std::filesystem::path& root){
    for(auto kind:kinds) {
        auto d=value(ch::load_template(root/"templates/character"/(std::string(kind)+".yaml")));
        require(characters_.register_template(std::move(d))==ch::CharacterError::none,"character template");
    }
}
void ActorLifecycleSystem::initialize_actors(){
    require(actors_.size()==4,"initial actor layout");
    inventory_system_.create_player_bags();
    require(assets_.add_player("nautilus_tool",1)==inv::InventoryError::none,"create tool");
    actors_.assign_id(0,create_actor(NAUTILUS_PLAYER));inventory_system_.attach(actors_.player().id);
    const double x[]={-6,5,7},z[]={-3,-6,-8};
    for(size_t i=1;i<actors_.size();++i){
        auto& a=actors_[i];a.kind=i==1?NAUTILUS_RABBIT:NAUTILUS_BEAST;
        a.pose=a.nest=place(x[i-1],z[i-1],config_.radius);actors_.assign_id(i,create_actor(a.kind));
    }
}
void ActorLifecycleSystem::spawn_combatants(const std::filesystem::path& root,const std::string& yaml){
    const auto n=yaml.empty()?YAML::LoadFile((root/"templates/combat/actors.yaml").string()):YAML::Load(yaml);
    require(n.IsMap()&&n.size()==2&&n["schema_version"].as<uint32_t>()==1&&n["actors"].IsSequence()&&n["actors"].size()<=128,"combatant config");
    uint32_t total=0;
    for(const auto& row:n["actors"]){
        const bool scattered=row["count"].IsDefined();
        const auto count=scattered?row["count"].as<uint32_t>():1u;
        require(count<=128-total,"combatant count");total+=count;
        require(row.IsMap()&&row.size()==(scattered?4u:5u)&&row["gear"].IsSequence()&&row["spares"].IsSequence(),"combatant row");
        const auto x=scattered?0.:row["x_m"].as<double>(),z=scattered?0.:row["z_m"].as<double>();
        const auto faction=row["faction"].as<std::string>();
        require(std::isfinite(x)&&std::isfinite(z)&&std::hypot(x,z)<config_.radius*2&&
            (faction=="settlers"||faction=="raiders"||faction=="wildlife"),"combatant placement or faction");
        for(uint32_t instance=0;instance<count;++instance){
            ActorRuntime actor;actor.kind=NAUTILUS_PLAYER;actor.pose=place(x,z,config_.radius);
            // 出生区外围遇水或障碍时沿等距圆向两侧寻找空地。
            const double range=std::hypot(x,z);
            if(range>12&&!safe_spawn(actor.pose.p)){
                for(int i=1;i<=360;++i){
                    const double angle=std::atan2(z,x)+(i%2?1:-1)*((i+1)/2)*std::numbers::pi/180;
                    actor.pose=place(range*std::cos(angle),range*std::sin(angle),config_.radius);
                    if(safe_spawn(actor.pose.p))break;
                }
                if(!safe_spawn(actor.pose.p))continue;
            }
            actor.random_spawn=scattered;
            if(scattered)require(random_combatant_pose(actor.pose,total-count+instance,instance<2),"星球可用敌人出生空间不足");
            actor.nest=actor.pose;
            actor.id=create_actor(actor.kind,faction);actor.enable_weapon_control();
            for(const auto& item:row["gear"]){
                const auto gear=inventory_system_.gear_index(item.as<std::string>());
                require(gear>=0&&inventory_system_.equip_npc(actor.id,static_cast<uint32_t>(gear+1)),"combatant gear");
            }
            for(const auto& item:row["spares"]){
                const auto gear=inventory_system_.gear_index(item.as<std::string>());
                require(gear>=0&&(inventory_system_.gear_slot(gear)==gamekit::equipment::Slot::main_hand||inventory_system_.gear_slot(gear)==gamekit::equipment::Slot::off_hand),"combatant spare");
                const auto instance=inventory_system_.grant_npc_item(actor.id,static_cast<uint32_t>(gear+1));
                require(instance!=0,"combatant spare capacity");actor.ai_weapon_items.push_back(instance);
            }
            for(uint32_t hand:{NAUTILUS_SLOT_MAIN_HAND,NAUTILUS_SLOT_OFF_HAND}){
                const auto held=inventory_system_.worn_item_for(actor.id,hand);
                if(held)actor.ai_weapon_items.push_back(held);
            }
            actors_.append(std::move(actor));
        }
    }
}
uint64_t ActorLifecycleSystem::create_actor(uint32_t kind,std::string_view faction){
    return value(characters_.create(std::string("nautilus_")+kinds[kind],faction));
}
void ActorLifecycleSystem::respawn(size_t index){
    auto& a=actors_[index];
    // 完整会话拥有各模块；死亡实例不复活，工具仍保留原物品 ID。
    InventorySystem::Recovery recovery{};
    const auto old_id=a.id;
    const auto faction=value(characters_.get_snapshot(old_id)).faction;
    recovery=inventory_system_.release_for_respawn(a.id);
    if(index!=0)action_system_.clear_actor_actions(a);
    combat_executor_.remove_arrows(old_id);
    require(characters_.destroy(a.id)==ch::CharacterError::none,"destroy actor");
    actors_.assign_id(index,create_actor(a.kind,faction));
    // 重生刷新落点，极端拥挤时保留原巢穴。
    if(a.random_spawn)random_combatant_pose(a.nest,static_cast<uint32_t>(a.id),false);
    a.pose=a.nest;a.target_id=0;a.support_offset_m=0;
    if(index==0)inventory_system_.attach(a.id);
    if(index!=0){a.set_mode(NAUTILUS_IDLE);if(a.control)*a.control={};a.height_=a.vertical_speed_=0;a.stance_=NAUTILUS_WALK;if(a.combat)*a.combat={};inventory_system_.restore_after_respawn(a.id,recovery);}
    else a.mode=NAUTILUS_IDLE;
    a.status.clear();a.ai_perceived=a.ai_goal_valid=false;a.ai_food.reset();a.ai_follow=a.ai_observed_player=0;
    a.simulation_lod=0;a.idle_steps=0;a.last_decision_tick=a.last_perception_tick=0;
    a.ai_threat_tick=a.ai_notice_tick=a.ai_roam_tick=0;
    a.ai_hold_goal_s=0;a.ai_last_switch_tick=a.ai_last_defense_tick=a.ai_retreat_since_tick=0;
    spatial_system_.update_actor(actors_,a);
    if(index==0){
        combat_state().aim_ray_.reset();
        action_system_.clear_actor_actions(a);player_state().actions_.clear();player_actor().height_=player_actor().vertical_speed_=0;player_actor().status.guard_stun=combat_state().counter_left_=0;player_actor().stance_=NAUTILUS_WALK;
        action_system_.stop_sustained(a);combat_state().stamina_regen_delay_=0;player_state().jump_charge_s_=0;
        player_state().air_jump_ready_=player_state().air_jump_press_=false;
        inventory_system_.restore_after_respawn(a.id,recovery);
    }
}
bool ActorLifecycleSystem::random_combatant_pose(Pose& pose,uint32_t salt,bool nearby) const{
    std::mt19937 rng(planet_.seed()^0x831af3u^(salt*0x9e3779b9u));
    auto random=[&](){return double(rng())/4294967296.;};
    const double safe_distance=std::min(36.,config_.radius);
    for(int attempt=0;attempt<8192;++attempt){
        // 每类前两名优先出现在步行可达的外围，其余按球面面积均匀抽样。
        const double phi=2*std::numbers::pi*random();
        const double theta=nearby&&attempt<512&&config_.radius>=60?
            (safe_distance+30*random())/config_.radius:std::acos(2*random()-1);
        if(theta*config_.radius<safe_distance)continue;
        const Vec3 p{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
        if(!safe_spawn(p)||distance(p,actors_[0].pose.p)<safe_distance)continue;
        bool occupied=false;
        for(const auto& a:actors_)if(distance(p,a.pose.p)<3){occupied=true;break;}
        for(const auto& b:world_.buildings())if(distance(p,b.p)<5){occupied=true;break;}
        if(occupied)continue;
        pose={p,toward(p,Pose{}.p)};return true;
    }
    return false;
}
bool ActorLifecycleSystem::safe_spawn(Vec3 p) const{
    if(world_.water_at(p)||distance(p,Pose{}.p)<12)return false;
    for(const auto& a:actors_)if(distance(p,a.nest.p)<3)return false;
    for(const auto& s:world_.scenery())if(distance(p,s.p)<s.radius_m+config_.player_radius_m+.2)return false;
    for(const auto& r:world_.resources())if(distance(p,r.p)<resource_radius(r.kind)+config_.player_radius_m+.2)return false;
    for(const auto& b:world_.bushes())if(distance(p,b.p)<1)return false;
    return true;
}
void ActorLifecycleSystem::spawn_wildlife(){
    // 单独随机流，保证同 Seed 的出生点一致且不改变战斗随机序列。
    std::mt19937 rng(planet_.seed()^0x739a5d21u);
    auto random=[&](){return double(rng())/4294967296.;};
    auto spawn=[&](uint32_t kind,uint32_t count){
        for(uint32_t i=0;i<count;++i){
            const auto before=actors_.size();
            for(uint32_t attempt=0;attempt<4096;++attempt){
                const auto phi=2*std::numbers::pi*random();
                // 每类至少一只在出生区外围，其余均匀分布于陆地。
                double theta;
                if(i==0&&attempt<512)theta=(12+8*random())/config_.radius;
                else if(config_.radius>=90.&&i<=count/2&&attempt<512)theta=(25+45*random())/config_.radius;
                else theta=std::acos(2*random()-1);
                const Vec3 p{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
                if(!safe_spawn(p))continue;
                ActorRuntime a;a.kind=kind;a.pose=a.nest={p,toward(p,Pose{}.p)};a.id=create_actor(kind);
                actors_.append(std::move(a));break;
            }
            if(actors_.size()==before)throw std::runtime_error("星球可用出生空间不足");
        }
    };
    spawn(NAUTILUS_RABBIT,config_.wild_rabbits);
    spawn(NAUTILUS_BEAST,config_.wild_beasts);
}
}
