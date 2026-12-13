#include "nautilus/ecs/world/surface_scene.hpp"
#include "nautilus/surface/motion_state.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <numbers>

namespace nautilus {
namespace npc=business::civilization::npc;
std::vector<SurfaceScene::NpcOrder> SurfaceScene::npc_orders()const{
    std::vector<NpcOrder> orders;
    // 每条指令对应一个连续出生组，重生只替换组内实体。
    for(const auto& actor:actors_)
        if(actor.spawn.order&&(orders.empty()||orders.back()!=*actor.spawn.order))orders.push_back(*actor.spawn.order);
    return orders;
}
std::vector<EntityId> SurfaceScene::npc_entities(const NpcOrder& order)const{
    std::vector<EntityId> ids;
    for(const auto& actor:actors_)if(actor.spawn.order&&*actor.spawn.order==order)ids.push_back(actor.id);
    return ids;
}
bool SurfaceScene::issue_npc_order(const NpcOrder& order){
    if(!order.valid()||actors_.structure_locked()||!domain_.profiles_.contains(order.definition()))return false;
    for(const auto& current:npc_orders())if(current.duty==order.duty&&current.id==order.id)
        return current==order&&npc_entities(order).size()==order.count;
    if(std::count_if(actors_.begin(),actors_.end(),[](const auto& a){return !a.character;})+order.count>max_surface_spawns)return false;
    Pose origin;
    if(order.duty==npc::Duty::work){
        const auto point=NpcSystem::workplace(order);
        if(!point)return false;
        origin={*point,transport_tangent(origin.p,*point,origin.f)};
    }else if(order.duty==npc::Duty::reinforcement){
        for(const auto& actor:actors_)if(actor.player_controlled()&&actor.controller().player_id==order.target){
            origin=actor.pose;break;
        }
    }
    const auto& profile=domain_.profile(order.definition());
    const auto radius=movement_system_.body_profile(profile.appearance).radius;
    auto rows=YAML::Load(generation_.actors);
    YAML::Node row;
    row["definition_id"]=profile.definition_id;row["count"]=order.count;row["order"]=order.save();
    rows.push_back(row);
    auto next=YAML::Dump(rows);
    world_system_.refresh_obstacles();
    auto task=std::make_shared<const NpcOrder>(order);
    std::vector<EntityId> created;
    created.reserve(order.count);
    // 每个落点立即进入碰撞查询，整组成功后再发布出生列表。
    try{
        for(unsigned i=0;i<256&&created.size()<order.count;++i){
            auto pose=origin;
            turn(pose,i*std::numbers::pi/16.);
            nautilus::advance(pose,(3.+(i/32)*(radius*2+.2))/config_.radius);
            if(world_system_.water_at(pose.p)||!movement_system_.can_occupy(pose.p,radius))continue;
            pose.f=toward(pose.p,origin.p);
#ifdef NAUTILUS_PLANET_PHYSICS
            if(physics_actor_capacity_&&actors_.size()+1>physics_actor_capacity_)enable_planet_physics();
#endif
            const auto id=actor_lifecycle_.spawn_at(profile,pose,group_rules_,task);
            if(!id)break;
            created.push_back(id);
        }
    }catch(const std::exception&){
        for(auto id:created)retire_spawn(id);
        return false;
    }
    if(created.size()!=order.count){
        for(auto id:created)retire_spawn(id);
        return false;
    }
    generation_.actors.swap(next);
    return true;
}
bool SurfaceScene::recall_npc_order(const NpcOrder& order){
    if(!order.valid()||actors_.structure_locked())return false;
    const auto ids=npc_entities(order);
    if(ids.size()!=order.count)return false;
    auto rows=YAML::Load(generation_.actors);
    for(size_t i=0;i<rows.size();++i){
        const auto row=rows[i];
        if(!row["order"]||NpcOrder::restore(row["order"])!=order)continue;
        rows.remove(i);
        auto next=YAML::Dump(rows);
        for(auto id:ids)retire_spawn(id);
        generation_.actors.swap(next);
        return true;
    }
    return false;
}
void SurfaceScene::retire_spawn(EntityId id){
    auto& actor=*actors_.find(id);
    const auto role=actor.profile.role;
    if(!retire_actor(actor))throw std::logic_error("NPC 退场失败");
    inventory_system_.release_actor(id);
    characters_.destroy(id);
    world_system_.entities().retire(id,role);
}
EntityId SurfaceScene::spawn_actor(uint64_t session,const std::string& definition){
    const auto* player=controlled_actor(session);
    if(!player||!domain_.profiles_.contains(definition))return 0;
    const auto& profile=domain_.profile(definition);
    if(profile.role==EntityKind::character||std::count_if(actors_.begin(),actors_.end(),
        [](const auto& a){return !a.character;})>=max_surface_spawns)return 0;
    world_system_.refresh_obstacles();
    const auto radius=movement_system_.body_profile(profile.appearance).radius;
    Pose target;
    for(int i=0;;++i){
        if(i==16)return 0;
        target=player->pose;
        turn(target,i*std::numbers::pi/8.);
        nautilus::advance(target,3./config_.radius);
        if(!world_system_.water_at(target.p)&&movement_system_.can_occupy(target.p,radius))break;
    }
    // 存档按出生组顺序匹配实体，实际巢穴位置由 SpawnIdentity 恢复。
    auto rows=YAML::Load(generation_.actors);
    YAML::Node row;
    row["definition_id"]=definition;
    row["x_m"]=0;
    row["z_m"]=0;
    rows.push_back(row);
    auto next=YAML::Dump(rows);
#ifdef NAUTILUS_PLANET_PHYSICS
    if(physics_actor_capacity_&&actors_.size()+1>physics_actor_capacity_)enable_planet_physics();
#endif
    const auto id=actor_lifecycle_.spawn_at(profile,target,group_rules_);
    if(id)generation_.actors.swap(next);
    return id;
}
bool SurfaceScene::remove_actor(EntityId id){
    auto* actor=actors_.find(id);
    if(!actor||actor->character||actor->spawn.order||actors_.structure_locked())return false;
    auto index=std::count_if(actors_.begin(),actors_.begin()+*actors_.index_of(id),[](const auto& a){return !a.character;});
    auto rows=YAML::Load(generation_.actors);
    for(size_t i=0;i<rows.size();++i){
        auto row=rows[i];
        const auto count=row["count"].as<int>(1);
        if(index>=count){index-=count;continue;}
        if(row["definition_id"].Scalar()!=actor->profile.definition_id)return false;
        if(count>1)row["count"]=count-1;
        else rows.remove(i);
        auto next=YAML::Dump(rows);
        retire_spawn(id);
        generation_.actors.swap(next);
        return true;
    }
    return false;
}
bool SurfaceScene::relocate_character(uint64_t id,Vec3 position){
    auto* actor=resident_actor(id);
    const auto length=std::hypot(position.x,position.y,position.z);
    if(!actor||!std::isfinite(length)||length<1e-9)return false;
    const auto p=scale(position,1/length);
    world_system_.refresh_obstacles();
    if(!movement_system_.can_occupy(p,config_.player_radius_m,actor->id))return false;
    const auto facing=transport_tangent(actor->pose.p,p,actor->pose.f);
    action_system_.pause(*actor);
    action_system_.clear_actor_actions(*actor);
    static_cast<MotionState&>(*actor)={};
    actor->pose={p,facing};
    sync_surface_motion(*actor);
    spatial_system_.update_actor(actors_,*actor);
    return true;
}
std::optional<uint64_t> SurfaceScene::next_weather(uint64_t tick,uint32_t type)const{
    if(type>NAUTILUS_STORM)return {};
    // 只查询天气切换点，找到目标前不改变世界时间。
    for(unsigned i=0;i<32;++i){
        const auto state=environment_system_.forecast(tick).state;
        if(state.type==type)return tick;
        tick+=static_cast<uint64_t>(std::llround(state.remaining_s*simulation_hz));
    }
    return {};
}
uint32_t SurfaceScene::create_building(uint64_t session,uint32_t kind,double rotation){
    const auto* player=controlled_actor(session);
    if(!player)return NAUTILUS_OWNERSHIP_REQUIRED;
    return world_system_.place_building(*player,kind,rotation,NAUTILUS_ASSET_PRIVATE);
}
bool SurfaceScene::update_production(uint64_t session,uint64_t building,bool start){
    const auto* player=controlled_actor(session);
    if(!player||!building)return false;
    if(start)return world_system_.facility_action(*player,building,NAUTILUS_START_JOB,0,0)==NAUTILUS_OK;
    return world_system_.finish_production(*player,building);
}
}
