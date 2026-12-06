#pragma once
#include "nautilus/actor/actor_command.hpp"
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
    double jump_charge_s_=0; // 地面按住空格累计的蓄力时长，松开后清空
    bool air_jump_ready_=false,air_jump_press_=false;
    void apply_jump_input(uint32_t command,bool air,bool started) noexcept {
        const auto tags=action_tags::apply_jump_input(action_tags::jump_input(air_jump_ready_,air_jump_press_),command,air,started);
        air_jump_ready_=(tags&action_tags::air_jump_ready)!=0;
        air_jump_press_=(tags&action_tags::air_jump_press)!=0;
    }
    // 每条闪避指令保存按键瞬间的方向；nullopt 是原生/网页前滚，零向量表示后撤。
    std::deque<ActorCommand> actions_;
};
// 武器战斗上下文为可选组件，角色属性及武器定义不在此复制。
using PlayerState=ActorInputState; // 旧输入适配器的类型名，不再代表玩家身份
// 能力运行数据：有限时长动作仍由 StateController 持有权威时间线。
struct AbilityRuntime {
    std::optional<uint64_t> melee_target_; // 只保存实例 ID，死亡重生后旧目标自动失效
    std::optional<size_t> gather_target_;
    Vec3 action_direction_{}; // 当前动作的世界指向，零向量使用原动画
    Vec3 swing_from_{}, swing_toward_{};
    double melee_step_m_=0;
    // 按键意图和准备阶段不结算伤害、不提前扣体力；同一全身动作组拥有阶段时钟。
    bool attack_input_held_=false,attack_release_pending_=false;
    double attack_hold_s_=0,attack_released_hold_s_=0;
    uint64_t attack_press_target_=0;
    ActorId projectile_target_=0; // NPC 发射时使用稳定目标 ID，玩家仍使用镜头瞄准
    double attack_windup_=0,attack_recovery_=0,attack_active_=0;
    uint32_t attack_gear_=0,switch_gear_=0; // 换装目标定义保留到动作结束
    InputChannel attack_channel_=InputChannel::primary,attack_input_channel_=InputChannel::primary;
    uint64_t attack_item_=0,attack_input_item_=0; // 正式动作及按住意图分别绑定装备实例
    bool attack_resolved_=false,attack_heavy_=false,attack_counter_=false;
    const AttackDefinition* attack_definition_=nullptr;
    uint32_t combo_step_=0;
    double stamina_regen_delay_=0;
    SustainedAbility sustained; // 格挡、瞄准共享持续能力生命周期
    double attack_damage_scale_=1,attack_impact_scale_=1,counter_left_=0;
    bool attack_landed_=false;
    nautilus_combat_debug attack_debug_{},last_attack_debug_{}; // 固定大小诊断计数，不做额外空间查询
    std::array<Vec3,2> last_blade_{}; // 同一动作连续固定步末端的世界刃线
    ActorId blade_actor_=0;uint64_t blade_serial_=0;double blade_elapsed_=-1;
    std::vector<uint64_t> attack_hits_; // 同一次挥击按实例 ID 去重，重生实例也不会继承旧命中记录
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

struct ActorRuntime {
    // 玩家身份跨重生保留。NPC 的 player_id 为零，离线玩家的 session 为零。
    uint64_t player_id=0,session=0;
    bool present()const noexcept{return !player_id||session!=0;}
    Pose pose,nest;
    ActorId id=0;
    uint32_t kind=NAUTILUS_PLAYER,mode=NAUTILUS_IDLE;
    ActorId target_id=0;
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
    std::optional<size_t> ai_food;
    ActorId ai_follow=0,ai_observed_player=0;
    uint64_t ai_threat_tick=0,ai_notice_tick=0,ai_roam_tick=0;
    Vec3 ai_roam_goal{};
    bool random_spawn=false; // 随机分布的战斗角色重生时重新选点
    std::vector<uint64_t> ai_weapon_items; // AI 可选装备实例，仅引用库存权威
    // AI 计划仅记录意图和冷却，不是能力时钟；重生后清空。
    double ai_hold_goal_s=0;
    uint64_t ai_last_switch_tick=0,ai_last_defense_tick=0,ai_retreat_since_tick=0;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
    uint64_t pending_item=0; // 待换装实例；同一动作组中点提交
    double height_=0,vertical_speed_=0;
    double support_offset_m=0; // 实际支撑面相对业务地表采样的径向差值
    uint32_t stance_=NAUTILUS_WALK;
    StatusState status;
    StateController state;
    std::unique_ptr<ActorInputState> control; // 通用意图组件，玩家和武装 NPC 均使用
    std::unique_ptr<AbilityRuntime> combat; // 持武器角色按需分配；野兽冲撞使用轻量时间线

    void enable_weapon_control(){if(!control)control=std::make_unique<ActorInputState>();if(!combat)combat=std::make_unique<AbilityRuntime>();}
    bool start_action(const ActorCommand& command,double duration,const ActionRule& policy,gamekit::action::Tags tags) noexcept;
    // NPC 行为阶段沿用同一 Action Timeline，受击时不推进；不再维护重复 timer。
    void set_mode(uint32_t next,double duration=0);
    void advance_mode(double dt) noexcept {state.body().timeline.advance(dt);}
    double mode_remaining() const noexcept {return state.body().timeline.remaining();}
};
}
