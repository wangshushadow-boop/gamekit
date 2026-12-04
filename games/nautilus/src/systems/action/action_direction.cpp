#include "nautilus/systems/combat_executor.hpp"
#include <cmath>

namespace nautilus {
Vec3 CombatExecutor::action_origin(const ActorRuntime& actor,const AbilityExecution& action)const{
    const auto& profile=weapon_system_.profile(action.gear);
    const double h=profile.attack&&profile.attack->projectile?profile.attack->projectile->launch_height_m:geometry_.body(actor.kind).height*.5;
    return add(ground(actor),scale(actor.pose.p,actor.height_+h));
}
// 玩家和 NPC 使用同一个世界目标；镜头射线只是一种目标来源。
std::optional<Vec3> CombatExecutor::update_action_direction(ActorRuntime& actor,const AbilityExecution& action,Vec3 origin)const{
    auto& combat=*actor.combat;
    std::optional<Vec3> target;
    if(action.kind==AbilityKind::gather&&combat.gather_target_&&*combat.gather_target_<resources_.size()){
        const auto& node=resources_[*combat.gather_target_];
        const double h=node.kind==NAUTILUS_WOOD?geometry_.body(actor.kind).height*.5:spatial_system_.resource_radius(node.kind);
        target=scale(node.p,config_.radius+planet_.height(node.p)+h);
    }else if((action.kind==AbilityKind::aim||action.kind==AbilityKind::projectile)&&combat.aim_ray_){
        const auto& ray=*combat.aim_ray_;
        const auto offset=sub(ray.camera,origin);
        const double range=weapon_system_.range(action.gear)+std::sqrt(dot(offset,offset));
        const auto contact=trace_arrow(actor.id,ray.camera,ray.direction,range);
        target=add(ray.camera,scale(ray.direction,contact.distance));
        if(dot(sub(*target,origin),ray.direction)<=0)target=add(origin,scale(ray.direction,range));
    }else if(action.target&&action_system_.can_attack(actor.id,action.target)){
        if(auto index=actors_.index_of(action.target)){
            const auto body=hurt_body(actors_[*index]);
            target=scale(add(body.axis.a,body.axis.b),.5);
        }
    }
    const auto delta=target?sub(*target,origin):Vec3{};
    const double length=std::sqrt(dot(delta,delta));
    combat.action_direction_=length>1e-8?scale(delta,1/length):Vec3{};
    return target;
}
}
