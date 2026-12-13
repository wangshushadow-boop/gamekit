#include "nautilus/surface/motion_state.hpp"
#include "nautilus/ecs/systems/actor_lifecycle_system.hpp"
#include "nautilus/rules/combat_relations.hpp"
#include "nautilus/ecs/world/character_domain.hpp"
#include "gamekit/spawn/spawn.hpp"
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
namespace spawn=gamekit::spawn;
namespace {
constexpr const char* kinds[]={"player","rabbit","beast"};
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
void ActorLifecycleSystem::append_actor(ActorRuntime actor){
    const auto slot=actors_.size();
    const auto id=actor.id;
    require(actors_.append(std::move(actor)),"实体注册失败");
    try{spatial_system_.register_actor(actors_[slot],slot);}
    catch(...){
        spatial_system_.remove_actor(id);
        require(actors_.erase(id),"实体注册回滚失败");
        throw;
    }
}
void ActorLifecycleSystem::initialize_actors(){
    const double x[]={-6,5,7},z[]={-3,-6,-8};
    for(size_t i=0;i<3;++i){
        const auto kind=i==0?NAUTILUS_RABBIT:NAUTILUS_BEAST;
        ActorRuntime actor(create_actor(kind),{ControllerKind::ai});sync_surface_motion(actor);
        actor.kind=kind;
        actor.spawn.home_rabbit=i==0;
        actor.pose=actor.spawn.nest=place(x[i],z[i],config_.radius);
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
        require(spawn::fits_capacity(total,count,128),"combatant count");total+=count;
        require(row.IsMap()&&row.size()==(scattered?4u:5u)&&row["gear"].IsSequence()&&row["spares"].IsSequence(),"combatant row");
        const auto x=scattered?0.:row["x_m"].as<double>(),z=scattered?0.:row["z_m"].as<double>();
        const auto faction=row["faction"].as<std::string>();
        require(std::isfinite(x)&&std::isfinite(z)&&std::hypot(x,z)<config_.radius*2&&
            faction!="neutral"&&combat_factions().contains(faction),"combatant placement or faction");
        for(uint32_t instance=0;instance<count;++instance){
            auto pose=place(x,z,config_.radius);
            // 出生区外围遇水或障碍时沿等距圆向两侧寻找空地。
            const double range=std::hypot(x,z);
            if(range>12&&!safe_spawn(pose.p)){
                const auto alternate=spawn::find_point({360},[&](spawn::Attempt attempt)->std::optional<Pose>{
                    const int i=static_cast<int>(attempt.index)+1;
                    const double angle=std::atan2(z,x)+(i%2?1:-1)*((i+1)/2)*std::numbers::pi/180;
                    const auto candidate=place(range*std::cos(angle),range*std::sin(angle),config_.radius);
                    if(!safe_spawn(candidate.p))return std::nullopt;
                    return candidate;
                });
                if(!alternate)continue;
                pose=*alternate;
            }
            if(scattered){
                const auto candidate=random_combatant_pose(total-count+instance,instance<2);
                require(candidate.has_value(),"星球可用敌人出生空间不足");
                pose=*candidate;
            }
            ActorRuntime actor(create_actor(NAUTILUS_PLAYER,faction),{ControllerKind::ai});
            actor.spawn.random_spawn=scattered;actor.pose=actor.spawn.nest=pose;sync_surface_motion(actor);
            const auto id=actor.id;
            try{
            actor.ensure_input();actor.ensure_ability();
            for(const auto& item:row["gear"]){
                const auto gear=inventory_system_.gear_index(item.as<std::string>());
                require(gear>=0&&inventory_system_.equip_npc(actor.id,static_cast<uint32_t>(gear+1)),"combatant gear");
            }
            for(const auto& item:row["spares"]){
                const auto gear=inventory_system_.gear_index(item.as<std::string>());
                require(gear>=0&&(inventory_system_.gear_slot(gear)==NAUTILUS_SLOT_MAIN_HAND||inventory_system_.gear_slot(gear)==NAUTILUS_SLOT_OFF_HAND),"combatant spare");
                const auto instance=inventory_system_.grant_npc_item(actor.id,static_cast<uint32_t>(gear+1));
                require(instance!=0,"combatant spare capacity");actor.ai.weapon_items.push_back(instance);
            }
            for(uint32_t hand:{NAUTILUS_SLOT_MAIN_HAND,NAUTILUS_SLOT_OFF_HAND}){
                const auto held=inventory_system_.worn_item_for(actor.id,hand);
                if(held)actor.ai.weapon_items.push_back(held);
            }
            append_actor(std::move(actor));
            }catch(...){inventory_system_.release_actor(id);characters_.destroy(id);throw;}
        }
    }
}
uint64_t ActorLifecycleSystem::create_actor(uint32_t kind,std::string_view faction){
    const auto id=world_.entities().actor(generated_kind(kind));
    require(characters_.create(id,std::string("nautilus_")+kinds[kind],faction)==ch::CharacterError::none,"角色数值初始化失败");
    return id;
}
void ActorLifecycleSystem::respawn(size_t index){
    auto& current=actors_[index];
    const auto old_id=current.id;
    // 先构造完整新行，避免遗漏旧实例的命令、碰撞反馈、状态效果或 AI 记忆。
    const auto prepare=[&](ActorId id){
        ActorRuntime next(id,current.controller());
        next.character=current.character;
        next.kind=current.kind;
        next.spawn=current.spawn;
        next.ai.weapon_items=current.ai.weapon_items;
        next.action.state=current.action.state;
        next.action.state.reset();
        if(current.control)next.ensure_input();
        if(current.combat)next.ensure_ability();
        // 重生搜索耗尽时沿用原出生点，首次生成则必须找到合法位置。
        if(next.spawn.random_spawn)next.spawn.nest=random_combatant_pose(static_cast<uint32_t>(id),false).value_or(next.spawn.nest);
        next.pose=next.spawn.nest;
        sync_surface_motion(next);
        return next;
    };
    if(current.character){
        require(domain_!=nullptr,"驻留角色缺少角色域");
        auto next=prepare(old_id);
        domain_->renew_body(*current.character,old_id);
        combat_executor_.retire_actor(old_id);
        require(actors_.replace(index,std::move(next)),"驻留角色重生失败");
        spatial_system_.update_actor(actors_,actors_[index]);
        return;
    }
    const auto kind=current.kind;
    const auto faction=value(characters_.get_snapshot(old_id)).faction;
    SceneEntities::Reservation reservation(world_.entities(),generated_kind(kind));
    auto next=prepare(reservation.id());
    const auto replacement=next.id;
    require(characters_.create(replacement,std::string("nautilus_")+kinds[kind],faction)==ch::CharacterError::none,"角色数值重建失败");
    InventorySystem::Recovery recovery;
    try{recovery=inventory_system_.release_for_respawn(old_id);}
    catch(...){characters_.destroy(replacement);throw;}
    inventory_system_.restore_after_respawn(replacement,recovery);
    require(characters_.destroy(old_id)==ch::CharacterError::none,"destroy actor");
    combat_executor_.retire_actor(old_id);
    require(actors_.replace(index,std::move(next)),"临时实体重生失败");
    reservation.commit();
    spatial_system_.remove_actor(old_id);
    world_.entities().retire(old_id,generated_kind(kind));
    spatial_system_.register_actor(actors_[index],index);
}
std::optional<Pose> ActorLifecycleSystem::random_combatant_pose(uint32_t salt,bool nearby) const{
    std::mt19937 rng(planet_.seed()^0x831af3u^(salt*0x9e3779b9u));
    auto random=[&](){return double(rng())/4294967296.;};
    const double safe_distance=std::min(36.,config_.radius);
    return spawn::find_point({8192,512},[&](spawn::Attempt attempt)->std::optional<Pose>{
        // 每类前两名优先出现在步行可达的外围，其余按球面面积均匀抽样。
        const double phi=2*std::numbers::pi*random();
        const double theta=nearby&&attempt.preferred&&config_.radius>=60?
            (safe_distance+30*random())/config_.radius:std::acos(2*random()-1);
        if(theta*config_.radius<safe_distance)return std::nullopt;
        const Vec3 p{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
        if(!safe_spawn(p)||distance(p,Pose{}.p)<safe_distance)return std::nullopt;
        for(const auto& hit:spatial_system_.cells().range_candidates(p,5,layer(Layer::actor)|layer(Layer::building))){
            if(distance(p,hit.position)<(hit.layer==Layer::actor?3.:5.))return std::nullopt;
        }
        return Pose{p,toward(p,Pose{}.p)};
    });
}
bool ActorLifecycleSystem::safe_spawn(Vec3 p) const{
    if(world_.water_at(p)||distance(p,Pose{}.p)<12)return false;
    const auto mask=layer(Layer::nest)|layer(Layer::scenery)|layer(Layer::resource)|layer(Layer::bush);
    const auto padding=config_.player_radius_m+.2;
    for(const auto& hit:spatial_system_.cells().range_candidates(p,std::max(3.,spatial_system_.obstacle_extent()+padding),mask)){
        double gap=hit.layer==Layer::nest?3.:1.;
        if(hit.layer==Layer::scenery)gap=world_.scenery()[hit.payload].radius_m+padding;
        if(hit.layer==Layer::resource)gap=resource_radius(world_.resources()[hit.payload].kind)+padding;
        if(distance(p,hit.position)<gap)return false;
    }
    return true;
}
void ActorLifecycleSystem::spawn_wildlife(){
    // 单独随机流，保证同 Seed 的出生点一致且不改变战斗随机序列。
    std::mt19937 rng(planet_.seed()^0x739a5d21u);
    auto random=[&](){return double(rng())/4294967296.;};
    auto populate=[&](uint32_t kind,uint32_t count){
        for(uint32_t i=0;i<count;++i){
            const auto pose=spawn::find_point({4096,512},[&](spawn::Attempt attempt)->std::optional<Pose>{
                const auto phi=2*std::numbers::pi*random();
                // 每类至少一只在出生区外围，其余均匀分布于陆地。
                double theta;
                if(i==0&&attempt.preferred)theta=(12+8*random())/config_.radius;
                else if(config_.radius>=90.&&i<=count/2&&attempt.preferred)theta=(25+45*random())/config_.radius;
                else theta=std::acos(2*random()-1);
                const Vec3 p{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
                if(!safe_spawn(p))return std::nullopt;
                return Pose{p,toward(p,Pose{}.p)};
            });
            require(pose.has_value(),"星球可用出生空间不足");
            ActorRuntime a(create_actor(kind),{ControllerKind::ai});
            a.kind=kind;a.pose=a.spawn.nest=*pose;sync_surface_motion(a);
            const auto id=a.id;
            try{append_actor(std::move(a));}catch(...){characters_.destroy(id);throw;}
        }
    };
    populate(NAUTILUS_RABBIT,config_.wild_rabbits);
    populate(NAUTILUS_BEAST,config_.wild_beasts);
}
}
