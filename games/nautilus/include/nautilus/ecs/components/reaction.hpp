#pragma once
#include "nautilus/ecs/components/motion_types.hpp"
#include "nautilus/ecs/components/status_effect.hpp"

namespace nautilus {
struct ReactionState {
    gamekit::status_effect::EffectSet effects;
    PushMotion push;
    double poise_damage=0;
    bool staggered()const noexcept{return (effects.tags()&action_tags::staggered)!=0;}
    void clear_reactions()noexcept{effects.clear();push={};poise_damage=0;}
};
}
