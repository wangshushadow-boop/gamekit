#include "nautilus/actor/world_query.hpp"
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/weapon_system.hpp"
#include <limits>
namespace nautilus {
void WorldRayTrace::actor(ActorId id,Capsule body,const std::optional<std::pair<SocketFrame,ShieldProfile>>& shield)noexcept{
    if(!id)return;
    // 使用完整射线计算接触，避免截短到前一接触点后浮点误差破坏同距仲裁。
    const Segment path{origin_,add(origin_,scale(direction_,length_))};
    const auto body_hit=ray_capsule(path,body);
    const auto shield_hit=shield?segment_box(path,shield->first,shield->second):std::nullopt;
    const bool guarded=shield_hit&&(!body_hit||*shield_hit<=*body_hit+1e-8);
    const auto hit=guarded?shield_hit:body_hit;
    if(!hit)return;
    const double distance=length_*(*hit);
    if(distance>nearest_.distance+1e-9)return;
    // 同距目标按稳定实例 ID 决定，不依赖 AOI/容器枚举顺序。
    if(nearest_.hit&&std::abs(distance-nearest_.distance)<=1e-9&&(!nearest_.actor||id>=nearest_.actor))return;
    nearest_={distance,id,true,guarded};
}
void WorldRayTrace::obstacle(Vec3 up,double ground_radius,double radius,double height)noexcept{
    if(const auto hit=ray_cylinder_distance(origin_,direction_,length_,scale(up,ground_radius),up,radius,height);
        hit&&*hit<=nearest_.distance+1e-9)nearest_={*hit,0,true,false};
}
void WorldRayTrace::terrain(std::optional<double> hit)noexcept{
    if(hit&&*hit<=nearest_.distance)nearest_={*hit,0,true,false};
}
bool gatherable(const ActorRuntime& actor,Vec3 up,bool ready,const Config& config,bool directional)noexcept{
    if(!ready)return false;
    const double d=angular(actor.pose.p,up)*config.radius;
    if(d>config.reach)return false;
    return !directional||(actor.height_<=config.charge_height&&
        (d<.001||dot(actor.pose.f,toward(actor.pose.p,up))>=0.7071067811865476));
}
std::optional<size_t> nearest_gather_resource(const ActorRuntime& actor,const Config& cfg,const ActorWorldQuery& world,
    std::optional<uint32_t> kind,bool directional){
    if(!world.resources_near||!world.resource)return {};
    double nearest=cfg.reach;std::optional<size_t> best;
    for(const auto i:world.resources_near(world.user,actor.pose.p,cfg.reach)){
        const auto row=world.resource(world.user,i);
        if(!row||(kind&&row->kind!=*kind)||!gatherable(actor,row->up,row->ready,cfg,directional))continue;
        const double d=angular(actor.pose.p,row->up)*cfg.radius;
        if(d<nearest||(d==nearest&&(!best||i>*best))){nearest=d;best=i;}
    }
    return best;
}
std::optional<ActorAimFacts> resolve_actor_aim(const ActorRuntime& actor,const AbilityExecution& action,
    const WeaponSystem& weapons,const ActorWorldQuery& world){
    if(!actor.combat||!world.geometry||!world.foot_radius)return {};
    const auto& geometry=*world.geometry;const auto& profile=weapons.profile(action.gear);
    const auto& c=*actor.combat;
    const double h=profile.attack&&profile.attack->projectile?profile.attack->projectile->launch_height_m:geometry.body(actor.kind).height*.5;
    const auto origin=scale(actor.pose.p,world.foot_radius(world.user,actor)+h);
    std::optional<Vec3> point;
    if(action.kind==AbilityKind::gather&&c.gather_target_){
        const auto node=world.resource?world.resource(world.user,*c.gather_target_):std::nullopt;
        if(!node)return {};
        const double height=node->kind==NAUTILUS_WOOD?geometry.body(actor.kind).height*.5:node->radius;
        point=scale(node->up,node->ground_radius+height);
    }else if(action.target&&action.target!=UINT64_MAX){
        const auto target=world.target?world.target(world.user,actor,action.target):std::nullopt;
        if(!target&&world.partial_world)return {};
        if(target&&target->attackable)point=scale(target->up,target->foot_radius+geometry.body(target->kind).height*.5);
    }
    if(!point&&(action.kind==AbilityKind::aim||action.kind==AbilityKind::projectile)&&c.aim_ray_){
        if(!world.ray_distance)return {};
        const auto& ray=*c.aim_ray_;
        const auto offset=sub(ray.camera,origin);
        const double range=weapons.range(action.gear)+std::sqrt(dot(offset,offset));
        const double contact=std::clamp(world.ray_distance(world.user,actor,ray.camera,ray.direction,range),0.,range);
        point=add(ray.camera,scale(ray.direction,contact));
        if(dot(sub(*point,origin),ray.direction)<=0)point=add(origin,scale(ray.direction,range));
    }
    return ActorAimFacts{origin,point};
}
bool set_actor_aim(ActorRuntime& actor,Vec3 camera,Vec3 direction,double foot_radius)noexcept{
    if(!actor.combat||!valid_unit(direction))return false;
    const auto offset=sub(camera,scale(actor.pose.p,foot_radius));
    if(!std::isfinite(dot(offset,offset))||dot(offset,offset)>70.*70.)return false;
    actor.combat->aim_ray_=AimRay{camera,direction};return true;
}
std::optional<ActorAimFacts> claim_projectile(ActorRuntime& actor,const AbilityExecution& action,
    const WeaponSystem& weapons,const ActorWorldQuery& world){
    if(!actor.combat||actor.combat->effect_started_||actor.state.body().timeline.id()!=NAUTILUS_PRIMARY_ACTION||
        action.kind!=AbilityKind::projectile)return {};
    const auto aim=resolve_actor_aim(actor,action,weapons,world);
    if(!aim)return {};
    actor.combat->action_direction_=action_direction(aim->origin,aim->point);
    actor.combat->effect_started_=true;actor.combat->aim_ray_.reset();
    return aim;
}
std::optional<double> ray_cylinder_distance(Vec3 origin,Vec3 direction,double length,Vec3 base,Vec3 up,double radius,double height)noexcept{
    const auto delta=sub(origin,base);
    const double y=dot(delta,up),dy=dot(direction,up);
    const auto side=add(delta,scale(up,-y)),velocity=add(direction,scale(up,-dy));
    const double a=dot(velocity,velocity),b=dot(side,velocity),c=dot(side,side)-radius*radius;
    double enter=0,leave=length;
    if(a>1e-12){
        const double disc=b*b-a*c;if(disc<0)return {};
        const double root=std::sqrt(disc);enter=std::max(enter,(-b-root)/a);leave=std::min(leave,(-b+root)/a);
    }else if(c>0)return {};
    if(std::abs(dy)>1e-9){
        const double lo=-y/dy,hi=(height-y)/dy;
        enter=std::max(enter,std::min(lo,hi));leave=std::min(leave,std::max(lo,hi));
    }else if(y<0||y>height)return {};
    return enter<=leave?std::optional<double>(enter):std::nullopt;
}
}
