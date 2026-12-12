#pragma once
#include "nautilus/geometry.hpp"
#include "nautilus/core/timing.hpp"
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
}
