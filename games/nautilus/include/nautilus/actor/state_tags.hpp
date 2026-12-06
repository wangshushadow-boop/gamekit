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
    movement_restricted=1ull<<22;
inline constexpr auto locomotion(bool air,bool walking) noexcept {
    return (air?airborne:grounded)|(walking?moving:0);
}
inline constexpr gamekit::action::Tags input(uint32_t flags,bool guarding) noexcept {
    return (guarding?guard_input:0)|(flags&NAUTILUS_INPUT_CROUCH?crouch_input:0)|(flags&NAUTILUS_INPUT_JUMP_HELD?jump_held:0);
}
}
