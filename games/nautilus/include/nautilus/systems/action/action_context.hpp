#pragma once
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/inventory_system.hpp"
#include "nautilus/systems/weapon_system.hpp"

namespace nautilus {
// 跨域副作用端口。只传明确请求，不允许动作组件反向调用组合根。
struct ActionEffects {
    void* user;
    void (*execute)(void*,const AbilityEffect&);
    void (*world_command)(void*,const ActorCommand&);
    void (*say)(void*,uint32_t);
};
// 共享依赖与配置，不拥有角色状态、不保存第二份动作时间线。
struct ActionContext {
    const Config& config_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    InventorySystem& inventory_system_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    const SpatialSystem& spatial_;
    ActionPolicies action_policies_;
    StatusRules status_rules_;
    const ActionEffects effects_;
    // 角色体力的唯一数值来源仍是 CharacterManager。
    CommandGate stamina_gate(CommandGate gate,const ActorRuntime& actor,double amount) const;
    bool has_stamina(const ActorRuntime& actor,double amount) const;
    bool spend_stamina(ActorRuntime& actor,double amount);
};
}
