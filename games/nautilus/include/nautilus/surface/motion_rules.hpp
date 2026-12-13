#pragma once
#include "nautilus/ecs/systems/motion_ports.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/surface/spatial_rules.hpp"

namespace nautilus {
// 人形使用移动配置的半径。高度及其他体型尺寸来自几何表。
inline BodyProfile surface_body_profile(const Config& config,unsigned kind,BodyProfile body)noexcept{
    if(kind==NAUTILUS_APPEARANCE_HUMAN)body.radius=config.player_radius_m;
    return body;
}
inline double surface_sweep_range(Vec3 delta,double radius,double other_radius)noexcept{
    return std::sqrt(dot(delta,delta))+radius+other_radius+.5;
}
// 权威星球和预测碰撞场景各自提供同一份地形的只读采样。
template<class Terrain>
ActorMotionFacts surface_motion_facts(const Terrain& terrain,Vec3 up,double speed)noexcept{
    return {speed,motion_surface_scale(terrain.surface(up))};
}
template<class Terrain>
double surface_ground_speed(const Config& config,const Terrain& terrain,Pose direction,double speed)noexcept{
    return motion_ground_speed(direction,speed,config.radius,config.gravity,[&](Vec3 p){return terrain.height(p);});
}
}
