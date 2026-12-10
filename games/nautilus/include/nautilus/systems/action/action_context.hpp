#pragma once
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/inventory_system.hpp"
#include "nautilus/systems/weapon_system.hpp"
#include <functional>
#include <optional>

namespace nautilus {
// 跨域副作用端口。只传明确请求，不允许动作组件反向调用组合根。
struct ActionEffects {
    void* user;
    void (*execute)(void*,const AbilityEffect&);
    void (*world_command)(void*,const ActorCommand&);
    void (*say)(void*,uint32_t);
};
// 动作规则只读取可见角色事实和装备事实。服务器接权威资产，预测接独立值状态；
// 端口不持有 Game，不允许预测器通过引用修改服务器属性、库存或世界。
struct ActionActorFacts {
    bool alive=false;
    float stamina=0,max_stamina=0,movement_speed_mps=0;
    std::string faction;
};
struct ActionAccess {
    std::function<std::optional<ActionActorFacts>(ActorId)> facts;
    std::function<bool(ActorId,float)> change_stamina;
    std::function<uint32_t(ActorId,uint32_t)> worn_gear;
    std::function<uint64_t(ActorId,uint32_t)> worn_item;
    std::function<uint32_t(ActorId,uint64_t)> item_gear;
    std::function<gamekit::equipment::Slot(uint32_t)> gear_slot;
    std::function<nautilus_error(ActorId,uint64_t,int32_t)> equip;
    std::function<bool(Vec3,Vec3)> visible;
    // 预测只持有相对本人的可攻击事实，不伪造其他角色阵营、生命或体力。
    std::function<bool(ActorId,ActorId)> known_attackable{};
    static ActionAccess authority(gamekit::character::CharacterManager&,InventorySystem&,const SpatialSystem&);
};
// 共享依赖与配置，不拥有角色状态、不保存第二份动作时间线。
struct ActionContext {
    const Config& config_;
    ActorRegistry& actors_;
    ActionAccess access_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    ActionPolicies action_policies_;
    StatusRules status_rules_;
    const ActionEffects effects_;
    // 权威端的唯一真实体力来源仍是 CharacterManager；预测仅操作自身估计值。
    CommandGate stamina_gate(CommandGate gate,const ActorRuntime& actor,double amount) const;
    bool has_stamina(const ActorRuntime& actor,double amount) const;
    bool spend_stamina(ActorRuntime& actor,double amount);
};
}
