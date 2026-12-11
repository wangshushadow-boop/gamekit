#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/systems/movement_system.hpp"
#include "nautilus/actor/actor_simulation.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
// 权威空间索引与实际碰撞适配；角色固定步规则位于 ActorSimulation。
double MovementSystem::max_body_radius() const noexcept {
    return std::max({config_.player_radius_m,bodies_[NAUTILUS_BEAST].radius,bodies_[NAUTILUS_RABBIT].radius});
}
std::optional<Pose> MovementSystem::player_spawn()const{
    // 所有玩家使用同一出生点搜索；中心可用则直接使用，否则向外搜索。
    const double radius=config_.player_radius_m;
    const double spacing=2*radius+.08;
    const auto center=Pose{};
    if(spatial_.clear_footprint(center.p,radius)&&std::none_of(actors_.begin(),actors_.end(),[&](const auto& other){
        return other.present()&&spatial_.distance(center.p,other.pose.p)<radius+body_radius(other.kind)+.04;
    }))return center;
    for(double offset=spacing;offset<std::numbers::pi*config_.radius;offset+=spacing){
        const double circumference=2*std::numbers::pi*config_.radius*std::sin(offset/config_.radius);
        const int samples=std::max(8,static_cast<int>(circumference/spacing));
        for(int i=0;i<samples;++i){
            const double a=i*2*std::numbers::pi/samples;
            auto candidate=place(offset*std::sin(a),-offset*std::cos(a),config_.radius);
            if(!spatial_.clear_footprint(candidate.p,radius))continue;
            const bool occupied=std::any_of(actors_.begin(),actors_.end(),[&](const auto& other){
                return other.present()&&spatial_.distance(candidate.p,other.pose.p)<radius+body_radius(other.kind)+.04;
            });
            if(occupied)continue;
            candidate.f=transport_tangent(Pose{}.p,candidate.p,Pose{}.f);
            return candidate;
        }
    }
    return std::nullopt;
}
bool MovementSystem::move_player(ActorRuntime& actor,Vec3 delta,double dt){
    std::vector<Collider> colliders;
    const double radius=body_radius(actor.kind);
    for(auto i:spatial_.actors_near(actor.pose.p,std::sqrt(dot(delta,delta))+radius+max_body_radius()+.5,actors_.size())){
        const auto& other=actors_[i];
        if(!other.id||other.id==actor.id||!other.present())continue;
        auto stats=characters_.get_snapshot(other.id);
        if(!stats||!stats.value.alive)continue;
        const auto frame=surface_actor_frame(other,config_.radius,planet_.height(other.pose.p));
        colliders.push_back({frame.origin,frame.up,body_radius(other.kind),bodies_[other.kind].height,other.id,other.kind,other.mode,0});
    }
    const auto from=actor.pose.p;
    player_motion_(actor,{radius,bodies_[actor.kind].height},delta,dt,colliders);
    spatial_.update_actor(actors_,actor);
    return dot(delta,delta)<1e-12||dot(sub(actor.pose.p,from),delta)*config_.radius>dot(delta,delta)*.01;
}
bool MovementSystem::move_reference(ActorRuntime& actor,double distance_m,bool avoid,bool slide){
    const auto from=actor.pose.p;
    std::vector<double> bodies;
    const double radius=body_radius(actor.kind);
    const double reach=std::abs(distance_m)+3*radius+.08+max_body_radius();
    for(auto i:spatial_.actors_near(actor.pose.p,reach,actors_.size())){
        const auto& other=actors_[i];
        if(other.id==actor.id||!other.id||!other.present())continue;
        if(surface_height(actor)>=surface_height(other)+bodies_[other.kind].height||
           surface_height(other)>=surface_height(actor)+bodies_[actor.kind].height)continue;
        const auto stats=characters_.get_snapshot(other.id);
        if(!stats||!stats.value.alive)continue;
        // 移动器加上移动方自身半径，同类和异类都按双方半径之和阻挡。
        const auto p=scale(other.pose.p,config_.radius);
        bodies.insert(bodies.end(),{p.x,p.y,p.z,body_radius(other.kind)});
    }
    const bool moved=spatial_.move_pose(actor.pose,distance_m,radius,avoid,slide,surface_height(actor),bodies);
    if(surface_height(actor)>0){
        // 垂直重力由 move_vertical 积分一次。按碰撞后的实际落点换算离地高度，
        // 避免腾空时随坡面抬升或下沉，受阻和侧滑也使用真实高差。
        surface_height(actor)+=planet_.height(from)-planet_.height(actor.pose.p);
        if(surface_height(actor)<=0){
            surface_height(actor)=surface_vertical_speed(actor)=0;
            actor.jump_motion.air_jump_ready_=false;
        }
    }
    sync_surface_motion(actor);spatial_.update_actor(actors_,actor);return moved;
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
            const double radius=body_radius(player.kind);
            for(auto i:spatial_.actors_near(player.pose.p,radius+max_body_radius(),actors_.size())){
                const auto& other=actors_[i];
                if(!other.id||other.id==player.id||!other.present())continue;
                const double top=surface_height(other)+bodies_[other.kind].height;
                if(top>previous||top<=surface_height(player)||
                   spatial_.distance(player.pose.p,other.pose.p)>=radius+body_radius(other.kind))continue;
                const auto stats=characters_.get_snapshot(other.id);
                if(stats&&stats.value.alive){surface_height(player)=top;surface_vertical_speed(player)=0;}
            }
        }
        if(surface_height(player)==0)player.jump_motion.air_jump_ready_=false;
    }
}
ActorMotionFacts MovementSystem::motion_facts(const ActorRuntime& player)const{
    double speed=value(characters_.get_snapshot(player.id)).effective_attributes.movement_speed_mps;
    // 无目标巡逻采用慢走，接敌恢复角色原有移速。
    if(player.ai_roam_tick&&!player.target_id)speed=std::min(speed,1.8);
    return {speed,motion_surface_scale(planet_.surface(player.pose.p))};
}
bool MovementSystem::submit_motion(ActorRuntime& actor,const MotionStep& motion,double dt){
    if(!actor.present()||actor.mode==NAUTILUS_REST||dt<=0)return false;
    apply_surface_launch(actor,motion.launch_velocity);
    if(uses_jolt(actor))return move_player(actor,motion.delta,dt);
    if(actor.detached())reference_vertical(actor,dt);
    sync_surface_motion(actor);
    const double length=std::sqrt(dot(motion.delta,motion.delta));
    if(length<1e-12)return true;
    const auto before=actor.pose;
    actor.pose.f=toward(before.p,motion.delta);
    const bool moved=move_reference(actor,length,motion.avoid,motion.slide);
    if(motion.keep_facing)actor.pose.f=transport_tangent(before.p,actor.pose.p,before.f);
    return moved;
}
ActorMotionPort MovementSystem::simulation_port() noexcept {
    return {this,
        [](void* u,const ActorRuntime& actor){return static_cast<MovementSystem*>(u)->motion_facts(actor);},
        [](void* u,Pose direction,double speed){return static_cast<MovementSystem*>(u)->ground_speed(direction,speed);},
        [](void* u,ActorRuntime& actor,const MotionStep& motion,double dt){return static_cast<MovementSystem*>(u)->submit_motion(actor,motion,dt);}
    };
}
}
