#pragma once

#include "gamekit/status_effect/status_effect.hpp"
#include "nautilus/rules/state_tags.hpp"
#include <array>
#include <cmath>
#include <stdexcept>

namespace nautilus::timed {
// 只有游戏层解释编号和标签。硬直覆盖时长，无敌和霸体刷新到较长时长。
using gamekit::status_effect::EffectDefinition;
using gamekit::status_effect::EffectId;
using gamekit::status_effect::EffectSet;
using gamekit::status_effect::StackPolicy;
inline constexpr EffectId hit_stun=1, guard_stun=2, hit_stun_cooldown=3, invulnerable=4, super_armor=5;
inline constexpr std::array rules{
    EffectDefinition{hit_stun,0,0,action_tags::staggered,StackPolicy::replace},
    EffectDefinition{guard_stun,0,0,action_tags::staggered,StackPolicy::replace},
    EffectDefinition{hit_stun_cooldown,0,0,0,StackPolicy::replace},
    EffectDefinition{invulnerable,0,0,action_tags::invulnerable,StackPolicy::refresh},
    EffectDefinition{super_armor,0,0,action_tags::super_armor,StackPolicy::refresh}
};

inline EffectDefinition definition(EffectId id,double duration_s) noexcept {
    if(!id||id>rules.size()||!std::isfinite(duration_s)||duration_s<=0)return {};
    auto rule=rules[id-1];
    rule.duration_s=duration_s;
    return rule;
}

inline void apply(EffectSet& effects,EffectId id,double duration_s){
    // 通用模块用 0 表示永久，游戏中的零时长硬直则表示解除。
    if(duration_s<=0||(id==hit_stun&&duration_s<=gamekit::action::time_epsilon)){
        if(id&&id<=rules.size()&&rules[id-1].policy==StackPolicy::replace)effects.remove_by_effect(id);
        return;
    }
    if(!effects.apply(definition(id,duration_s)))throw std::invalid_argument("非法角色状态效果");
}
}
