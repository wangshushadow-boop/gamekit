#pragma once
#include "nautilus/actor/state_tags.hpp"
#include "nautilus/actor/spatial_math.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
// 状态效果独立于动作时间线；NPC 硬直暂停原动作，玩家格挡硬直按规则中断动作。
struct StatusState {
    double hit_stun=0,guard_stun=0,hit_stun_cooldown=0;
    double push_remaining_m=0,push_remaining_s=0,poise_damage=0;
    Vec3 push_direction{};
    double invulnerable_s=0,super_armor_s=0;
    bool staggered() const noexcept{return hit_stun>gamekit::action::epsilon||guard_stun>0;}
    gamekit::action::Tags tags() const noexcept{
        namespace tag=action_tags;
        return (staggered()?tag::staggered:0)|(invulnerable_s>0?tag::invulnerable:0)|(super_armor_s>0?tag::super_armor:0);
    }
    // 相同效果刷新到较长持续时间；不同来源的标签以位或聚合。
    void grant_invulnerability(double duration) noexcept{if(std::isfinite(duration)&&duration>0)invulnerable_s=std::max(invulnerable_s,duration);}
    void grant_super_armor(double duration) noexcept{if(std::isfinite(duration)&&duration>0)super_armor_s=std::max(super_armor_s,duration);}
    void tick_common(double dt) noexcept{
        guard_stun=std::max(0.,guard_stun-dt);
        hit_stun_cooldown=std::max(0.,hit_stun_cooldown-dt);
        invulnerable_s=std::max(0.,invulnerable_s-dt);
        super_armor_s=std::max(0.,super_armor_s-dt);
    }
    void tick_hit_stun(double dt) noexcept{hit_stun=std::max(0.,hit_stun-dt);}
    void clear() noexcept{*this={};}
};
}
