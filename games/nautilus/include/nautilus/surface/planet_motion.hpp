#pragma once
#include "gamekit/movement/motion.hpp"
#include "gamekit/physics/physics.hpp"
#include "nautilus/surface/motion_state.hpp"
#include "nautilus/sphere.hpp"
#include <algorithm>
#include <cmath>

namespace nautilus {
// 球面角色运动值状态。权威与预测各自拥有实例，不包含会话、战斗或引擎对象。
// 调用方先完成动作准入与切向位移计算，并在独立场景更新障碍。
// 前置条件：dt>0、半径及角色尺寸有效、pose.p 为单位向量。
// 保持原服务端重力、台阶贴地和支撑面规则；不推进世界、动作或伤害。
template<class TerrainHeight>
bool step_planet_motion(gamekit::physics::World& world,MotionBodyState& state,bool& air_jump_ready,
                        double body_radius,double body_height,Vec3 delta,double dt,
                        bool integrate_gravity,double planet_radius,double gravity,
                        TerrainHeight&& terrain_height){
    auto vector=[](Vec3 v)->gamekit::physics::Vector{return {v.x,v.y,v.z};};
    const auto up=state.pose.p;
    const double ground=planet_radius+terrain_height(up)+surface_support_offset(state);
    // 支撑面承担静止角色的重力，防止在可行走斜坡上每步被推向坡底。
    const bool on_ground=surface_height(state)==0&&surface_vertical_speed(state)==0;
    // 仅提交末速度，位置由物理世界扫掠一次。
    const double speed=integrate_gravity&&!on_ground
        ?gamekit::movement::integrate(surface_vertical_speed(state),-gravity,dt).velocity:0.;
    const auto tangent_velocity=scale(delta,1./dt);
    const auto radial_velocity=scale(up,speed);
    const auto velocity=add(tangent_velocity,radial_velocity);
    const auto result=world.move_character({
        .foot=vector(scale(up,ground+surface_height(state))),
        .up=vector(up),
        .shape={body_radius,body_height},
        .velocity=vector(velocity),
        .dt=dt,
        .walk_on_ground=surface_height(state)==0&&surface_vertical_speed(state)<=0
    });
    const Vec3 foot{result.foot.x,result.foot.y,result.foot.z};
    const double radial=std::sqrt(dot(foot,foot));
    state.pose.p=scale(foot,1./radial);
    state.pose.f=transport_tangent(up,state.pose.p,state.pose.f);
    const double elevation=radial-planet_radius-terrain_height(state.pose.p);
    if(result.grounded&&speed<=0&&surface_vertical_speed(state)<=0){
        surface_height(state)=surface_vertical_speed(state)=0;
        surface_support_offset(state)=elevation;
        air_jump_ready=false;
    }else{
        if(integrate_gravity)surface_vertical_speed(state)=result.hit_ceiling&&speed>0?0.:speed;
        surface_height(state)=std::max(1e-5,elevation-surface_support_offset(state));
        surface_support_offset(state)=elevation-surface_height(state);
    }
    sync_surface_motion(state);
    // 无水平输入时垂直步进仍算成功；有输入时只计入沿意图方向的实际进度。
    const double requested=dot(delta,delta);
    return requested<1e-12 || dot(sub(state.pose.p,up),delta)*planet_radius>requested*.01;
}
}
