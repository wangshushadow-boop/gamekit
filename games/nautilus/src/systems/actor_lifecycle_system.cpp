#include "nautilus/surface/motion_state.hpp"
#include "nautilus/systems/actor_lifecycle_system.hpp"
#include "nautilus/character_domain.hpp"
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
void ActorLifecycleSystem::append_actor(ActorRuntime actor){
    const auto slot=actors_.size();
    const auto id=actor.id;
    actors_.append(std::move(actor));
    try{spatial_system_.register_actor(actors_[slot],slot);}
    catch(...){spatial_system_.remove_actor(id);actors_.erase(id);throw;}
}
void ActorLifecycleSystem::initialize_actors(){
    const double x[]={-6,5,7},z[]={-3,-6,-8};
    for(size_t i=0;i<3;++i){
        ActorRuntime actor;sync_surface_motion(actor);
        actor.kind=i==0?NAUTILUS_RABBIT:NAUTILUS_BEAST;
        actor.home_rabbit=i==0;
        actor.pose=actor.nest=place(x[i],z[i],config_.radius);
        actor.id=create_actor(actor.kind);
        const auto id=actor.id;
        try{append_actor(std::move(actor));}catch(...){characters_.destroy(id);throw;}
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
            ActorRuntime actor;sync_surface_motion(actor);actor.kind=NAUTILUS_PLAYER;actor.pose=place(x,z,config_.radius);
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
            actor.id=create_actor(actor.kind,faction);
            const auto id=actor.id;
            try{
            actor.ensure_input();actor.ensure_ability();
            for(const auto& item:row["gear"]){
                const auto gear=inventory_system_.gear_index(item.as<std::string>());
                require(gear>=0&&inventory_system_.equip_npc(actor.id,static_cast<uint32_t>(gear+1)),"combatant gear");
            }
            for(const auto& item:row["spares"]){
                const auto gear=inventory_system_.gear_index(item.as<std::string>());
                require(gear>=0&&(inventory_system_.gear_slot(gear)==gamekit::composition::Slot::main_hand||inventory_system_.gear_slot(gear)==gamekit::composition::Slot::off_hand),"combatant spare");
                const auto instance=inventory_system_.grant_npc_item(actor.id,static_cast<uint32_t>(gear+1));
                require(instance!=0,"combatant spare capacity");actor.ai_weapon_items.push_back(instance);
            }
            for(uint32_t hand:{NAUTILUS_SLOT_MAIN_HAND,NAUTILUS_SLOT_OFF_HAND}){
                const auto held=inventory_system_.worn_item_for(actor.id,hand);
                if(held)actor.ai_weapon_items.push_back(held);
            }
            append_actor(std::move(actor));
            }catch(...){inventory_system_.release_actor(id);characters_.destroy(id);throw;}
        }
    }
}
uint64_t ActorLifecycleSystem::create_actor(uint32_t kind,std::string_view faction){
    const auto id=world_.entities().actor(generated_kind(kind));
    return value(characters_.create_with_id(id,std::string("nautilus_")+kinds[kind],faction));
}
void ActorLifecycleSystem::respawn(size_t index){
    auto& a=actors_[index];
    const auto old_id=a.id;
    action_system_.clear_actor_actions(a);
    combat_executor_.retire_actor(old_id);
    if(a.character){
        require(domain_!=nullptr,"persistent actor without domain");
        domain_->renew_body(a.character->id);
    }else{
        // 场景生成的 NPC 由场景管理；持久角色的资产生命周期只由角色域推进。
        const auto faction=value(characters_.get_snapshot(old_id)).faction;
        SceneEntities::Reservation next(world_.entities(),generated_kind(a.kind));
        const auto replacement=value(characters_.create_with_id(next.id(),std::string("nautilus_")+kinds[a.kind],faction));
        InventorySystem::Recovery recovery;
        try{recovery=inventory_system_.release_for_respawn(old_id);}
        catch(...){characters_.destroy(replacement);throw;}
        inventory_system_.restore_after_respawn(replacement,recovery);
        require(characters_.destroy(old_id)==ch::CharacterError::none,"destroy actor");
        actors_.assign_id(index,replacement);
        next.commit();
        spatial_system_.remove_actor(old_id);
        world_.entities().retire(old_id,generated_kind(a.kind));
    }
    // 重生刷新落点，极端拥挤时保留原巢穴。
    if(a.random_spawn)random_combatant_pose(a.nest,static_cast<uint32_t>(a.id),false);
    a.pose=a.nest;a.target_id=0;reset_surface_motion(a);
    a.set_mode(NAUTILUS_IDLE);
    if(a.control)*a.control={};
    if(a.combat)*a.combat={};
    a.attack_motion={};a.autonomous_motion={};a.motion_feedback={};
    a.jump_motion={};a.stance_=NAUTILUS_WALK;a.pending_item=0;
    a.status.clear();a.ai_perceived=a.ai_goal_valid=false;a.ai_food.reset();a.ai_follow=a.ai_observed_player=0;
    a.simulation_lod=0;a.idle_steps=0;a.last_decision_tick=a.last_perception_tick=0;
    a.ai_threat_tick=a.ai_notice_tick=a.ai_roam_tick=0;
    a.ai_hold_goal_s=0;a.ai_last_switch_tick=a.ai_last_defense_tick=a.ai_retreat_since_tick=0;
    if(a.character)spatial_system_.update_actor(actors_,a);
    else spatial_system_.register_actor(a,index);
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
        if(!safe_spawn(p)||distance(p,Pose{}.p)<safe_distance)continue;
        bool occupied=false;
        for(const auto& hit:spatial_system_.cells().nearby(p,5,layer(Layer::actor)|layer(Layer::building))){
            if(distance(p,hit.position)<(hit.layer==Layer::actor?3.:5.)){occupied=true;break;}
        }
        if(occupied)continue;
        pose={p,toward(p,Pose{}.p)};return true;
    }
    return false;
}
bool ActorLifecycleSystem::safe_spawn(Vec3 p) const{
    if(world_.water_at(p)||distance(p,Pose{}.p)<12)return false;
    const auto mask=layer(Layer::nest)|layer(Layer::scenery)|layer(Layer::resource)|layer(Layer::bush);
    const auto padding=config_.player_radius_m+.2;
    for(const auto& hit:spatial_system_.cells().nearby(p,std::max(3.,spatial_system_.obstacle_extent()+padding),mask)){
        double gap=hit.layer==Layer::nest?3.:1.;
        if(hit.layer==Layer::scenery)gap=world_.scenery()[hit.slot].radius_m+padding;
        if(hit.layer==Layer::resource)gap=resource_radius(world_.resources()[hit.slot].kind)+padding;
        if(distance(p,hit.position)<gap)return false;
    }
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
                ActorRuntime a;sync_surface_motion(a);a.kind=kind;a.pose=a.nest={p,toward(p,Pose{}.p)};a.id=create_actor(kind);
                const auto id=a.id;
                try{append_actor(std::move(a));}catch(...){characters_.destroy(id);throw;}
                break;
            }
            if(actors_.size()==before)throw std::runtime_error("星球可用出生空间不足");
        }
    };
    spawn(NAUTILUS_RABBIT,config_.wild_rabbits);
    spawn(NAUTILUS_BEAST,config_.wild_beasts);
}
}
