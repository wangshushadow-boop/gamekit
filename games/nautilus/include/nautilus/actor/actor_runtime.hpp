#pragma once
#include "nautilus/actor/actor_command.hpp"
#include "nautilus/actor/controller_kind.hpp"
#include "nautilus/actor/motion_controller.hpp"
#include "nautilus/actor/state_controller.hpp"
#include "nautilus/actor/status_effect.hpp"
#include "nautilus/actor/ability_execution.hpp"
#include <deque>
#include <array>
#include <memory>
#include <vector>
namespace nautilus {
struct AttackDefinition;
struct AimRay { Vec3 camera,direction; };
// 仅保存输入和移动手势；战斗运行数据属于独立的可选组件。
struct ActorInputState {
    uint32_t flags_=0;
    int32_t walk_=0,steer_=0;
    std::optional<Vec3> walk_forward_;
    std::optional<Vec3> movement_;
    Vec3 facing_{};
    Vec3 dodge_direction_{}; // 闪避运动方向独立于身体朝向，随球面移动传递
    double dodge_distance_m_=0,dodge_invulnerable_s_=0;
    std::vector<double> dodge_curve_;
    // 每条闪避指令保存按键瞬间的方向；nullopt 是原生/网页前滚，零向量表示后撤。
    std::deque<ActorCommand> actions_;
    std::vector<nautilus_action_result> results_; // 最近固定步的准入/提交反馈，不进入快照
};
// 武器战斗上下文为可选组件，角色属性及武器定义不在此复制。
using PlayerState=ActorInputState; // 旧输入适配器的类型名，不再代表玩家身份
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
// 所有角色共享实例标识、球面位姿、受击状态及动作时钟；属性仍归 CharacterManager。
struct PursuitMemory {
    ActorId target=0;
    Pose clue; // 最后已知位置和移动方向
    bool retaliating=false;
    std::optional<uint64_t> started;
    std::optional<uint64_t> blocked_since;
    uint64_t observed=0;
    std::optional<uint64_t> lost;
    Vec3 goal{},progress{};
    uint64_t progress_tick=0;
    unsigned probe=0;
};

// 运行壳引用本场景角色域的稳定节点，离场时先撤销运行壳。
struct CharacterState {
    uint64_t id=0;
    ActorId actor=0;
    uint64_t wallet=0;
    uint32_t collection_mask=0;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
};
struct ControllerBinding {
    ControllerKind kind=ControllerKind::ai;
    uint64_t player_id=0,session=0;
};
struct ActorRuntime : MotionBodyState {
    // 驻留与控制是两种关系；无控制器的角色仍能参与物理、受击和场景快照。
    CharacterState* character=nullptr;
    ControllerBinding controller;
    bool player_controlled()const noexcept{return controller.kind==ControllerKind::player;}
    bool ai_controlled()const noexcept{return controller.kind==ControllerKind::ai;}
    bool present()const noexcept{return id!=0;}
    uint64_t acting_player_id()const noexcept{return present()&&mode!=NAUTILUS_REST?controller.player_id:0;}
    uint64_t wallet_id()const noexcept{return character?character->wallet:0;}
    uint32_t& collection_mask()noexcept{return character?character->collection_mask:transient_collection_mask_;}
    uint32_t collection_mask()const noexcept{return character?character->collection_mask:transient_collection_mask_;}
    Pose nest;
    ActorId id=0;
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
    StatusState status;
    JumpMotionState jump_motion; // 可选起跳机制的状态，与控制器输入和物理参考系无关
    AttackMotionState attack_motion; // 接敌预算和出手转向由运动域持有
    MotionContribution autonomous_motion; // 控制器的单步意图，消费后清空；不进入预测快照
    MotionFeedback motion_feedback; // 仅记录实际移动结果，供下一步 AI 决策
    StateController state;
    std::unique_ptr<ActorInputState> control; // 通用意图组件，玩家和武装 NPC 均使用
    std::unique_ptr<AbilityRuntime> combat; // 持武器角色按需分配；野兽冲撞使用轻量时间线

    void ensure_input(){if(!control)control=std::make_unique<ActorInputState>();}
    void ensure_ability(){if(!combat)combat=std::make_unique<AbilityRuntime>();}
    bool start_action(const ActorCommand& command,double duration,const ActionRule& policy,gamekit::action::Tags tags) noexcept;
    // AI 行为/休眠期限不是动作时钟，不能重置正在执行的能力。
    void set_mode(uint32_t next,double duration=0);
    void advance_behavior(double dt) noexcept {behavior_remaining_s_=std::max(0.,behavior_remaining_s_-dt);}
    double behavior_remaining() const noexcept {return behavior_remaining_s_;}
    uint32_t presentation_mode()const noexcept{
        if(mode==NAUTILUS_REST)return mode;
        switch(state.body().timeline.id()){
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
    uint32_t transient_collection_mask_=0;
};
inline void report_action(ActorRuntime& actor,const ActorCommand& command,ActionRequestResult result,uint32_t phase=NAUTILUS_ACTION_REQUEST){
    if(!actor.control)return;
    const bool equipment=command.kind==actor_switch_command||(command.kind>=NAUTILUS_QUICKSLOT_1&&command.kind<=NAUTILUS_QUICKSLOT_4);
    const auto serial=equipment?actor.state.equipment().timeline.serial():actor.state.body().timeline.serial();
    actor.control->results_.push_back({command.kind,static_cast<uint32_t>(result.status),phase,command.locked_id,serial});
}
}
