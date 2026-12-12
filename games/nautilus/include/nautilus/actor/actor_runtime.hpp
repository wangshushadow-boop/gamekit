#pragma once
#include "nautilus/actor/actor_command.hpp"
#include "gamekit/actor/runtime.hpp"
#include "gamekit/objective/objective.hpp"
#include "gamekit/perception_memory/perception_memory.hpp"
#include "nautilus/actor/motion_ports.hpp"
#include "nautilus/actor/motion_types.hpp"
#include "nautilus/actor/state_controller.hpp"
#include "nautilus/actor/status_effect.hpp"
#include "nautilus/actor/actor_abilities.hpp"
#include "nautilus/actor/ability_execution.hpp"
#include <deque>
#include <array>
#include <memory>
#include <vector>
namespace nautilus {
using gamekit::actor::ControllerKind;
struct AttackDefinition;
struct AimRay { Vec3 camera,direction; };
// 仅保存输入和移动手势；战斗运行数据属于独立的可选组件。
struct ActorInputState : Steering {
    uint32_t flags_=0;
    int32_t walk_=0,steer_=0;
    std::optional<Vec3> movement_;
    Vec3 facing_{};
    double dodge_distance_m_=0,dodge_invulnerable_s_=0;
    std::vector<double> dodge_curve_;
    // 每条闪避指令保存按键瞬间的方向；nullopt 是原生/网页前滚，零向量表示后撤。
    std::deque<ActorCommand> actions_;
    std::vector<nautilus_action_result> results_; // 最近固定步的准入/提交反馈，不进入快照
};
// 武器战斗上下文为可选组件，角色属性及武器定义不在此复制。
// 能力运行数据：有限时长动作仍由 StateController 持有权威时间线。
struct AbilityRuntime {
    std::optional<uint64_t> melee_target_; // 只保存实例 ID，死亡重生后旧目标自动失效
    std::optional<EntityId> gather_target_;
    Vec3 action_direction_{}; // 当前动作的世界指向，零向量使用原动画
    // 按键意图和准备阶段不结算伤害、不提前扣体力；同一全身动作组拥有阶段时钟。
    bool attack_input_held_=false,attack_release_pending_=false;
    double attack_hold_s_=0,attack_released_hold_s_=0;
    uint64_t attack_press_target_=0;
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
// 目击信息由感知记忆维护，追击和局部搜索策略属于游戏。
struct PursuitMemory {
    gamekit::perception_memory::Memory<Pose> sight;
    bool retaliating=false;
    std::optional<uint64_t> started;
    std::optional<uint64_t> blocked_since;
    Vec3 goal{},progress{};
    uint64_t progress_tick=0;
    unsigned probe=0;
};

// 图鉴条目和位号由游戏定义，存档和客户端共用这一映射。
inline constexpr uint32_t collection_entries=NAUTILUS_FOUND_BERRY|NAUTILUS_FOUND_WOOD|NAUTILUS_FOUND_STONE|
    NAUTILUS_FOUND_RABBIT|NAUTILUS_FOUND_BEAST|NAUTILUS_FOUND_WATER|NAUTILUS_FOUND_MOUNTAIN;

// 运行壳引用本场景角色域的稳定节点，离场时先撤销运行壳。
struct CharacterState {
    uint64_t id=0;
    ActorId actor=0;
    uint64_t wallet=0;
    gamekit::objective::Discovery collection{collection_entries};
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
};
struct ActorRuntime : gamekit::actor::Runtime, MotionState {
    CharacterState* character=nullptr;
    ActorRuntime()=default;
    explicit ActorRuntime(ActorId identity,gamekit::actor::ControllerBinding binding={}):Runtime{identity,binding}{}
    uint64_t acting_player_id()const noexcept{return present()&&mode!=NAUTILUS_REST?controller().player_id:0;}
    uint64_t wallet_id()const noexcept{return character?character->wallet:0;}
    auto& collection()noexcept{return character?character->collection:transient_collection_;}
    uint32_t collection_mask()const noexcept{
        const auto& progress=character?character->collection:transient_collection_;
        return static_cast<uint32_t>(progress.capture().found);
    }
    Pose nest;
    uint32_t kind=NAUTILUS_PLAYER,mode=NAUTILUS_IDLE;
    ActorId target_id=0; // AI 目标，不是能力实例的锁定目标
    ActorId innate_target=0; // 自身能力独立锁定目标，由动作域维护
    PursuitMemory pursuit;
    ActorId last_enemy=0;
    const char* disengage_reason=""; // 静态调试文本，归巢后仍可查看
    void record_disengage(const char* reason) noexcept{
        if(target_id){last_enemy=target_id;disengage_reason=reason;}
    }
    // 低频 AI 缓存只保存目标 ID 或果丛下标；运动仍逐固定步执行。
    bool ai_perceived=false,ai_goal_valid=false,ai_player_visible=false;
    uint32_t ai_action=0;
    uint8_t simulation_lod=0;
    uint32_t idle_steps=0; // 仅远端闲置移动的累计固定步
    uint64_t last_decision_tick=0,last_perception_tick=0;
    std::optional<EntityId> ai_food;
    ActorId ai_follow=0,ai_observed_player=0;
    uint64_t ai_threat_tick=0,ai_notice_tick=0,ai_roam_tick=0;
    Vec3 ai_roam_goal{};
    bool home_rabbit=false; // 初始家园兔，和角色数组位置无关
    bool random_spawn=false; // 随机分布的战斗角色重生时重新选点
    std::vector<uint64_t> ai_weapon_items; // AI 可选装备实例，仅引用库存权威
    // AI 计划仅记录意图和冷却，不是能力时钟；重生后清空。
    double ai_hold_goal_s=0;
    uint64_t ai_last_switch_tick=0,ai_last_defense_tick=0,ai_retreat_since_tick=0;
    auto& quickslots()noexcept{return character?character->quickslots:transient_quickslots_;}
    const auto& quickslots()const noexcept{return character?character->quickslots:transient_quickslots_;}
    uint64_t pending_item=0; // 待换装实例；同一动作组中点提交
    uint32_t stance_=NAUTILUS_WALK;
    // 仅缓存按当前身体和实际装备推导的授予关系。预测恢复后首次使用时重新绑定。
    mutable std::unique_ptr<ActorAbilities> abilities;
    gamekit::status_effect::EffectSet effects;
    PushMotion push;
    double poise_damage=0;
    bool staggered()const noexcept{return (effects.tags()&action_tags::staggered)!=0;}
    void clear_reactions()noexcept{effects.clear();push={};poise_damage=0;}
    StateController state;
    std::unique_ptr<ActorInputState> control; // 通用意图组件，玩家和武装 NPC 均使用
    std::unique_ptr<AbilityRuntime> combat; // 持武器角色按需分配；野兽冲撞使用轻量时间线

    void ensure_input(){if(!control)control=std::make_unique<ActorInputState>();}
    void ensure_ability(){if(!combat)combat=std::make_unique<AbilityRuntime>();}
    std::optional<StateController> prepare_action(const ActorCommand& command,double duration,
        const ActionRule& policy,gamekit::action::Tags tags)const noexcept;
    bool start_action(const ActorCommand& command,double duration,const ActionRule& policy,gamekit::action::Tags tags) noexcept;
    // AI 行为/休眠期限不是动作时钟，不能重置正在执行的能力。
    void set_mode(uint32_t next,double duration=0);
    void advance_behavior(double dt) noexcept {behavior_remaining_s_=std::max(0.,behavior_remaining_s_-dt);}
    double behavior_remaining() const noexcept {return behavior_remaining_s_;}
    uint32_t presentation_mode()const noexcept{
        if(mode==NAUTILUS_REST)return mode;
        switch(state.body().id()){
            case innate_windup_action:return NAUTILUS_WINDUP;
            case innate_contact_action:return NAUTILUS_CHARGE;
            case innate_recovery_action:return NAUTILUS_RECOVER;
            case innate_interrupted_action:return NAUTILUS_STUNNED;
            default:return mode;
        }
    }
private:
    double behavior_remaining_s_=0;
    // NPC 和客户端预测无需持久角色域，使用同一访问接口的本地状态。
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> transient_quickslots_{};
    gamekit::objective::Discovery transient_collection_{collection_entries};
};
inline void report_action(ActorRuntime& actor,const ActorCommand& command,ActionRequestResult result,uint32_t phase=NAUTILUS_ACTION_REQUEST){
    if(!actor.control)return;
    const bool equipment=command.kind==actor_switch_command||(command.kind>=NAUTILUS_QUICKSLOT_1&&command.kind<=NAUTILUS_QUICKSLOT_4);
    const auto serial=equipment?actor.state.equipment().serial():actor.state.body().serial();
    actor.control->results_.push_back({command.kind,static_cast<uint32_t>(result.status),phase,command.locked_id,serial});
}
}
