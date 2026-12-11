#pragma once
#include "gamekit/action/action_controller.hpp"
#include "nautilus/nautilus_api.h"
namespace nautilus::action_tags {
// 游戏级标签固定分配位；字符串只在配置加载时使用。
inline constexpr gamekit::action::Tags alive=1ull<<0,grounded=1ull<<1,airborne=1ull<<2,
    staggered=1ull<<3,guard_input=1ull<<4,crouch_input=1ull<<5,attacking=1ull<<6,evading=1ull<<7,
    moving=1ull<<8,sprinting=1ull<<9,guard_pose=1ull<<10,crouch_pose=1ull<<11,jump_held=1ull<<12,
    dead=1ull<<13,charging=1ull<<14,switching=1ull<<15,armed=1ull<<16,guard_capable=1ull<<17,
    projectile_capable=1ull<<18,invulnerable=1ull<<19,super_armor=1ull<<20,poise_boosted=1ull<<21,
    movement_restricted=1ull<<22,air_jump_ready=1ull<<23,air_jump_press=1ull<<24,stable=1ull<<25;
inline constexpr gamekit::action::Tags jump_input(bool ready,bool air_press) noexcept {
    return (ready?air_jump_ready:0)|(air_press?air_jump_press:0);
}
// 空中按键即使未能起跳也消费随后的松键；只有成功发动才改变剩余跳数。
inline constexpr gamekit::action::Tags apply_jump_input(gamekit::action::Tags tags,uint32_t command,bool air,bool started) noexcept {
    if(command==NAUTILUS_JUMP_PRESS){
        tags=(tags&~air_jump_press)|(air?air_jump_press:0);
        if(air&&started)tags&=~air_jump_ready;
    }else if(command==NAUTILUS_JUMP){
        tags&=~air_jump_press;
        if(started)tags|=air_jump_ready;
    }
    return tags;
}
inline constexpr gamekit::action::Tags body(uint32_t timeline,bool complete=false) noexcept {
    if(timeline==NAUTILUS_ATTACK_PRESS)return attacking|charging;
    if(timeline==NAUTILUS_PRIMARY_ACTION&&!complete)return attacking;
    if(timeline==NAUTILUS_DODGE_FORWARD||timeline==NAUTILUS_STEP_EVADE)return evading;
    return 0;
}
inline constexpr gamekit::action::Tags stance(uint32_t value) noexcept {
    if(value==NAUTILUS_SPRINT)return sprinting;
    if(value==NAUTILUS_CROUCH)return crouch_pose;
    if(value==NAUTILUS_GUARD)return guard_pose;
    return 0;
}
inline constexpr auto locomotion(bool supported,bool detached,bool walking) noexcept {
    return (supported?grounded:0)|(detached?airborne:stable)|(walking?moving:0);
}
inline constexpr gamekit::action::Tags input(uint32_t flags,bool guarding) noexcept {
    return (guarding?guard_input:0)|(flags&NAUTILUS_INPUT_CROUCH?crouch_input:0)|(flags&NAUTILUS_INPUT_JUMP_HELD?jump_held:0);
}
}
