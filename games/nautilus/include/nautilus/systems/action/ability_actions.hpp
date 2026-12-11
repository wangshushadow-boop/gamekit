#pragma once
#include "nautilus/systems/action/action_queries.hpp"

namespace nautilus {
// 能力执行：攻击准备、提交、连段、持续姿态和自身能力；不维护第二份时钟。
class AbilityActions {
public:
    AbilityActions(ActionContext& ctx,const ActionQueries& queries):ctx_(ctx),queries_(queries){}
    void clear_attack_buffer(ActorRuntime& actor) noexcept;
    void begin_combat_debug(ActorRuntime& actor) noexcept;
    void cancel_attack(ActorRuntime& actor) noexcept;
    void clear_attack_input(ActorRuntime& actor) noexcept;
    bool begin_attack_prepare(ActorRuntime& actor, uint64_t locked_id,bool chain=false);
    CommandGate press_gate(const ActorRuntime& actor,InputChannel channel) const;
    CommandGate weapon_gate(const ActorRuntime& actor,const AttackDefinition& definition,InputChannel channel,bool prepared,const StateController& state) const;
    bool release_ready(const ActorRuntime& actor) const;
    bool can_release_prepare(const ActorRuntime& actor,InputChannel channel) const;
    CommandGate attack_gate(const ActorRuntime& actor,const AttackDefinition& definition,InputChannel channel) const;
    CommandGate guard_interrupt_gate(const ActorRuntime& actor) const;
    CommandGate sustained_gate(const ActorRuntime& actor,const ResolvedBinding& binding,bool before_actions=false) const;
    ActionRequestResult attack_press(ActorRuntime& actor, uint64_t locked_id,InputChannel channel=InputChannel::primary);
    ActionRequestResult attack_release(ActorRuntime& actor,InputChannel channel=InputChannel::primary);
    void update_attack_prepare(ActorRuntime& actor, double dt,bool approaching);
    ActionRequestResult primary_action(ActorRuntime& actor, uint64_t locked_id,bool heavy=false,InputChannel channel=InputChannel::primary);
    void consume_buffered_attack(ActorRuntime& actor);
    AbilityTick advance_weapon(ActorRuntime& actor,double dt,bool approaching);
    void finish_ability(ActorRuntime& actor);
    bool advance_innate(ActorRuntime& actor,double dt);
    void finish_contact(ActorRuntime& actor,bool obstructed=false);
    void interrupt_innate(ActorRuntime& actor,double duration);
    AbilityKind update_sustained(ActorRuntime& actor,double dt);
    void stop_sustained(ActorRuntime& actor)noexcept;
    bool start_weapon_attack(ActorRuntime& actor,const AttackDefinition& definition,ActorId target,uint32_t combo,bool prepared=false,double prefix=0.,InputChannel channel=InputChannel::primary);
    void clear_definition_references()noexcept;
    bool start_innate(const AbilityRequest& request);
    void tick_attack_hold(ActorRuntime& actor,double dt);
private:
    void select_target(ActorRuntime&,ActorId);
    bool can_begin_prepare(const ActorRuntime& actor,const AttackDefinition& definition) const;
    ActionContext& ctx_;
    const ActionQueries& queries_;
};
}
