#pragma once
#include "gamekit/physics/world.hpp"
#include "nautilus/sphere.hpp"
#include <algorithm>
#include <cmath>

namespace nautilus {
// 球面角色运动值状态。权威与预测各自拥有实例，不包含会话、战斗或引擎对象。
struct PlanetMotionState {
    Pose pose;
    double height_m=0;
    double vertical_speed_mps=0;
    double support_offset_m=0;
    bool air_jump_ready=false;
};

// 调用方先完成动作准入与切向位移计算，并在独立场景更新障碍。
// 前置条件：dt>0、半径及角色尺寸有效、pose.p 为单位向量。
// 保持原服务端重力、台阶贴地和支撑面规则；不推进世界、动作或伤害。
template<class TerrainHeight>
void step_planet_motion(gamekit::physics::World& world,PlanetMotionState& state,
                        double body_radius,double body_height,Vec3 delta,double dt,
                        bool integrate_gravity,double planet_radius,double gravity,
                        TerrainHeight&& terrain_height){
    auto vector=[](Vec3 v)->gamekit::physics::Vector{return {v.x,v.y,v.z};};
    const auto up=state.pose.p;
    const double ground=planet_radius+terrain_height(up)+state.support_offset_m;
    // 支撑面承担静止角色的重力，防止在可行走斜坡上每步被推向坡底。
    const bool on_ground=state.height_m==0&&state.vertical_speed_mps==0;
    const double speed=integrate_gravity&&!on_ground?state.vertical_speed_mps-gravity*dt:0.;
    const auto tangent_velocity=scale(delta,1./dt);
    const auto radial_velocity=scale(up,speed);
    const Vec3 velocity{tangent_velocity.x+radial_velocity.x,
                        tangent_velocity.y+radial_velocity.y,
                        tangent_velocity.z+radial_velocity.z};
    const auto result=world.move(vector(scale(up,ground+state.height_m)),vector(up),body_radius,body_height,
                                 vector(velocity),dt,state.height_m==0&&state.vertical_speed_mps<=0);
    const Vec3 foot{result.foot.x,result.foot.y,result.foot.z};
    const double radial=std::sqrt(dot(foot,foot));
    state.pose.p=scale(foot,1./radial);
    state.pose.f=transport_tangent(up,state.pose.p,state.pose.f);
    const double elevation=radial-planet_radius-terrain_height(state.pose.p);
    if(result.grounded&&speed<=0&&state.vertical_speed_mps<=0){
        state.height_m=state.vertical_speed_mps=0;
        state.support_offset_m=elevation;
        state.air_jump_ready=false;
    }else{
        if(integrate_gravity)state.vertical_speed_mps=result.hit_ceiling&&speed>0?0.:speed;
        state.height_m=std::max(1e-5,elevation-state.support_offset_m);
        state.support_offset_m=elevation-state.height_m;
    }
}
}
