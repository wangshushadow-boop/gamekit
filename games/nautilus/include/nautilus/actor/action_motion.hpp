#pragma once
#include "nautilus/sphere.hpp"
#include <algorithm>
#include <cmath>
#include <span>

namespace nautilus {
// flags 仅含已通过动作准入的输入。移动域和预测表现使用相同的姿态优先级。
inline uint32_t movement_stance(uint32_t flags,bool forward) noexcept {
    if(flags&(NAUTILUS_INPUT_PRIMARY|NAUTILUS_INPUT_SECONDARY))return NAUTILUS_GUARD;
    if(flags&NAUTILUS_INPUT_CROUCH)return NAUTILUS_CROUCH;
    if(forward&&(flags&NAUTILUS_INPUT_SPRINT))return NAUTILUS_SPRINT;
    return NAUTILUS_WALK;
}
inline double stance_speed(uint32_t stance,bool aiming,double walk,double sprint,double crouch) noexcept {
    if(aiming||stance==NAUTILUS_CROUCH||stance==NAUTILUS_GUARD)return crouch;
    return stance==NAUTILUS_SPRINT?sprint:walk;
}
// 当前地表的分类及速度倍率由运动规则唯一维护，AI 查询、快照和预测均复用。
inline bool motion_is_water_surface(uint32_t surface) noexcept {
    return surface==NAUTILUS_WATER||surface==NAUTILUS_RIVER;
}
inline double motion_surface_scale(uint32_t surface) noexcept {
    return motion_is_water_surface(surface)?.5:1.;
}
struct MotionPace {double speed,surface_scale;};
inline MotionPace motion_pace(uint32_t stance,bool aiming,double walk,double sprint,double crouch,uint32_t surface) noexcept {
    return {stance_speed(stance,aiming,walk,sprint,crouch),motion_surface_scale(surface)};
}
inline double jump_launch_speed(bool air,double charge,double minimum,double maximum) noexcept {
    return air?maximum:std::lerp(minimum,maximum,std::clamp(charge,0.,1.));
}
inline double dodge_progress(uint32_t command,double elapsed,double duration,std::span<const double> curve) noexcept {
    const double t=std::clamp(elapsed/duration,0.,1.);
    if(command==NAUTILUS_STEP_EVADE)return t*t*(3-2*t);
    if(curve.empty())return 0;
    const double x=t*(curve.size()-1);
    const auto i=static_cast<std::size_t>(x);
    return i+1==curve.size()?curve.back():std::lerp(curve[i],curve[i+1],x-i);
}

// 沿同一地表采样计算坡面步速。服务端与预测均先计算米制位移再进入 Jolt。
template<class TerrainHeight>
double motion_ground_speed(Pose direction,double speed_mps,double radius,double gravity,TerrainHeight&& height) noexcept {
    if(speed_mps==0)return 0;
    constexpr double stride_m=.4,response_s=.3;
    const double half_arc=std::copysign(.5*stride_m/radius,speed_mps);
    Pose behind=direction;
    advance(behind,-half_arc);advance(direction,half_arc);
    const double rise=height(direction.p)-height(behind.p),path=std::hypot(stride_m,rise);
    const double speed=std::abs(speed_mps);
    const double along=std::clamp(speed-gravity*rise/path*response_s,.5*speed,1.3*speed);
    return std::copysign(along*(stride_m/path),speed_mps);
}
inline constexpr double motion_step_s=.02;
}
