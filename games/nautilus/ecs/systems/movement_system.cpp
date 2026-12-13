#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/business/simulation/motion.hpp"
#include "nautilus/ecs/systems/movement_system.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
template<class T> auto value(T result){if(!result)throw std::runtime_error("Game Kit operation failed");return std::move(result.value);}
}
// 权威空间索引与实际碰撞适配；角色固定步规则位于 ActorSimulation。
double MovementSystem::max_body_radius() const noexcept {
    return std::max({config_.player_radius_m,bodies_[NAUTILUS_APPEARANCE_BEAST].radius,bodies_[NAUTILUS_APPEARANCE_RABBIT].radius});
}
bool MovementSystem::can_occupy(Vec3 p,double radius,ActorId ignore)const{
    if(!spatial_.clear_footprint(p,radius))return false;
    for(auto i:spatial_.actors_near(p,radius+max_body_radius()+.04,actors_.size())){
        const auto& other=actors_[i];
        if(other.id!=ignore&&other.present()&&spatial_.distance(p,other.pose.p)<radius+body_radius(other.profile.appearance)+.04)return false;
    }
    return true;
}
std::optional<Pose> MovementSystem::player_spawn(std::span<const Pose> reserved)const{
    // 所有玩家使用同一出生点搜索；中心可用则直接使用，否则向外搜索。
    const double radius=config_.player_radius_m;
    const double spacing=2*radius+.08;
    const auto center=Pose{};
    // 同一批安置的离线角色尚未入场，预留位置同样需要保持间距。
    auto available=[&](Vec3 p){
        return can_occupy(p,radius)&&std::ranges::none_of(reserved,[&](const Pose& pose){
            return spatial_.distance(p,pose.p)<2*radius+.04;
        });
    };
    if(available(center.p))return center;
    for(double offset=spacing;offset<std::numbers::pi*config_.radius;offset+=spacing){
        const double circumference=2*std::numbers::pi*config_.radius*std::sin(offset/config_.radius);
        const int samples=std::max(8,static_cast<int>(circumference/spacing));
        for(int i=0;i<samples;++i){
            const double a=i*2*std::numbers::pi/samples;
            auto candidate=place(offset*std::sin(a),-offset*std::cos(a),config_.radius);
            if(!available(candidate.p))continue;
            candidate.f=transport_tangent(Pose{}.p,candidate.p,Pose{}.f);
            return candidate;
        }
    }
    return std::nullopt;
}
bool MovementSystem::move_player(ActorRuntime& actor,Vec3 delta,double dt){
    std::vector<Collider> colliders;
    const double radius=body_radius(actor.profile.appearance);
    for(auto i:spatial_.actors_near(actor.pose.p,std::sqrt(dot(delta,delta))+radius+max_body_radius()+.5,actors_.size())){
        const auto& other=actors_[i];
        if(!other.id||other.id==actor.id||!other.present())continue;
        auto stats=characters_.get_snapshot(other.id);
        if(!stats||!stats.value.alive)continue;
        const auto frame=surface_actor_frame(other,config_.radius,planet_.height(other.pose.p));
        colliders.push_back({frame.origin,frame.up,body_radius(other.profile.appearance),bodies_[other.profile.appearance].height,other.id,other.profile.appearance,other.behavior.mode,0});
    }
    return player_motion_(actor,{radius,bodies_[actor.profile.appearance].height},delta,dt,colliders);
}
bool MovementSystem::move_reference(ActorRuntime& actor,const MotionStep& motion,double dt){
    if(actor.detached())reference_vertical(actor,dt);
    sync_surface_motion(actor);
    const double distance_m=std::sqrt(dot(motion.delta,motion.delta));
    if(distance_m<1e-12)return true;
    const auto before=actor.pose;
    actor.pose.f=toward(before.p,motion.delta);
    std::vector<double> bodies;
    const double radius=body_radius(actor.profile.appearance);
    const double reach=std::abs(distance_m)+3*radius+.08+max_body_radius();
    for(auto i:spatial_.actors_near(actor.pose.p,reach,actors_.size())){
        const auto& other=actors_[i];
        if(other.id==actor.id||!other.id||!other.present())continue;
        if(surface_height(actor)>=surface_height(other)+bodies_[other.profile.appearance].height||
           surface_height(other)>=surface_height(actor)+bodies_[actor.profile.appearance].height)continue;
        const auto stats=characters_.get_snapshot(other.id);
        if(!stats||!stats.value.alive)continue;
        // 移动器加上移动方自身半径，同类和异类都按双方半径之和阻挡。
        const auto p=scale(other.pose.p,config_.radius);
        bodies.insert(bodies.end(),{p.x,p.y,p.z,body_radius(other.profile.appearance)});
    }
    const bool moved=spatial_.move_pose(actor.pose,distance_m,radius,motion.avoid,motion.slide,surface_height(actor),bodies);
    if(motion.keep_facing)actor.pose.f=transport_tangent(before.p,actor.pose.p,before.f);
    if(surface_height(actor)>0){
        // 垂直重力由 move_vertical 积分一次。按碰撞后的实际落点换算离地高度，
        // 避免腾空时随坡面抬升或下沉，受阻和侧滑也使用真实高差。
        surface_height(actor)+=planet_.height(before.p)-planet_.height(actor.pose.p);
        if(surface_height(actor)<=0){
            surface_height(actor)=surface_vertical_speed(actor)=0;
            actor.jump_motion.air_jump_ready_=false;
        }
    }
    sync_surface_motion(actor);
    return moved;
}
// 地形与坡度查询供共享角色模拟及轻量动物使用。
bool MovementSystem::water_at(Vec3 p)const{
    return motion_is_water_surface(planet_.surface(p));
}
double MovementSystem::ground_speed(Pose direction,double speed_mps)const noexcept{
    return motion_ground_speed(direction,speed_mps,config_.radius,config_.gravity,[this](Vec3 p){return planet_.height(p);});
}
void MovementSystem::reference_vertical(ActorRuntime& player,double dt){
    if(surface_vertical_speed(player)||surface_height(player)){
        const double previous=surface_height(player);
        spatial_.move_vertical(player,dt);
        // 越过低矮生物后若仍在其上方，下落时先落在身体顶部。
        if(surface_height(player)<previous){
            const double radius=body_radius(player.profile.appearance);
            for(auto i:spatial_.actors_near(player.pose.p,radius+max_body_radius(),actors_.size())){
                const auto& other=actors_[i];
                if(!other.id||other.id==player.id||!other.present())continue;
                const double top=surface_height(other)+bodies_[other.profile.appearance].height;
                if(top>previous||top<=surface_height(player)||
                   spatial_.distance(player.pose.p,other.pose.p)>=radius+body_radius(other.profile.appearance))continue;
                const auto stats=characters_.get_snapshot(other.id);
                if(stats&&stats.value.alive){surface_height(player)=top;surface_vertical_speed(player)=0;}
            }
        }
        if(surface_height(player)==0)player.jump_motion.air_jump_ready_=false;
    }
}
ActorMotionFacts MovementSystem::motion_facts(const ActorRuntime& player)const{
    double speed=value(characters_.get_snapshot(player.id)).effective_attributes.at("movement_speed_mps");
    // 无目标巡逻采用慢走，接敌恢复角色原有移速。
    if(player.ai.roam_tick&&!player.ai.target_id)speed=std::min(speed,1.8);
    return {speed,motion_surface_scale(planet_.surface(player.pose.p))};
}
MotionResult MovementSystem::submit_motion(ActorRuntime& actor,const MotionStep& motion,double dt){
    if(actors_.find(actor.id)!=&actor||actor.profile.appearance>=bodies_.size())return MotionResult::rejected;
    const business::simulation::motion::CollisionFacts facts{this,
        [](void* user,ActorRuntime& a,const MotionStep& step,double seconds){
            auto& system=*static_cast<MovementSystem*>(user);
            return system.uses_jolt(a)?system.move_player(a,step.delta,seconds):system.move_reference(a,step,seconds);
        },
        [](void* user,const ActorRuntime& a){
            auto& system=*static_cast<MovementSystem*>(user);
            system.spatial_.update_actor(system.actors_,a);
        }
    };
    return business::simulation::motion::submit_motion(actor,motion,dt,facts);
}
ActorMotionPort MovementSystem::simulation_port() noexcept {
    return {this,
        [](void* u,const ActorRuntime& actor){return static_cast<MovementSystem*>(u)->motion_facts(actor);},
        [](void* u,Pose direction,double speed){return static_cast<MovementSystem*>(u)->ground_speed(direction,speed);},
        [](void* u,ActorRuntime& actor,const MotionStep& motion,double dt){return static_cast<MovementSystem*>(u)->submit_motion(actor,motion,dt);}
    };
}
}
