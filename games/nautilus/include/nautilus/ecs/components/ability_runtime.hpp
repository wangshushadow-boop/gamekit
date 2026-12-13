#pragma once
#include "nautilus/ecs/components/ability_execution.hpp"
#include "nautilus/ecs/components/actor_command.hpp"
#include <cstdint>
#include <optional>

namespace nautilus {
struct AttackDefinition;
struct AimRay { Vec3 camera,direction; };

// 武器角色按需分配执行上下文，有限动作的唯一时钟在 StateController 中。
struct AbilityRuntime {
    std::optional<uint64_t> melee_target_; // 只保存实例 ID，死亡重生后旧目标自动失效
    std::optional<EntityId> gather_target_;
    Vec3 action_direction_{}; // 当前动作的世界指向，零向量使用原动画
    // 按键意图和准备阶段不结算伤害、不提前扣体力；同一全身动作组拥有阶段时钟。
    bool attack_input_held_=false,attack_release_pending_=false;
    double attack_hold_s_=0,attack_released_hold_s_=0;
    // 已松键的一击可能仍在接敌；下一击的按键不得覆盖它的目标。
    ActorId attack_press_target_=0,attack_released_target_=0;
    ActorId preparation_target()const noexcept{
        return attack_release_pending_?attack_released_target_:attack_press_target_;
    }
    ActorId projectile_target_=0; // NPC 发射时使用稳定目标 ID，玩家仍使用镜头瞄准
    double attack_windup_=0,attack_recovery_=0,attack_active_=0;
    uint32_t attack_gear_=0,switch_gear_=0; // 换装目标定义保留到动作结束
    InputChannel attack_channel_=InputChannel::primary,attack_input_channel_=InputChannel::primary;
    uint64_t attack_item_=0,attack_input_item_=0; // 正式动作及按住意图分别绑定装备实例
    // 有效段是否已发出一次性效果请求，由共享模拟核心维护，不表示实际命中。
    bool effect_started_=false,attack_heavy_=false,attack_counter_=false;
    double projectile_charge_=1.;
    const AttackDefinition* attack_definition_=nullptr;
    uint32_t combo_step_=0;
    double stamina_regen_delay_=0;
    SustainedAbility sustained; // 格挡、瞄准共享持续能力生命周期
    double attack_damage_scale_=1,attack_impact_scale_=1,counter_left_=0;
    nautilus_combat_debug attack_debug_{},last_attack_debug_{}; // 固定大小诊断计数，不做额外空间查询
    std::optional<AimRay> aim_ray_;
};
}
