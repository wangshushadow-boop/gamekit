#pragma once
#include "nautilus/actor/spatial_math.hpp"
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

inline constexpr double motion_step_s=.02;
}
