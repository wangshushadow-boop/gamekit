#include "nautilus/systems/action/locomotion_actions.hpp"
#include "nautilus/actor/action_motion.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
CommandGate LocomotionActions::air_jump_gate() const {
    auto rule=ctx_.action_policies_.air_jump;
    rule.required_tags|=action_tags::airborne|action_tags::air_jump_ready;
    return {rule,Admission::start};
}

CommandGate LocomotionActions::jump_gate(const ActorRuntime& actor) const {
    if(queries_.buffered_dodge(actor))return {};
    const auto& rule=ctx_.action_policies_.jump;
    auto gate=actor.state.arbitration_gate(rule,queries_.attack_remaining(actor)>0,queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_JUMP),false,action_tags::attacking,NAUTILUS_CANCEL_JUMP);
    gate.reject_tags|=action_tags::air_jump_press;
    return gate;
}

bool LocomotionActions::press_jump(ActorRuntime& actor) {
    const auto tags=queries_.actor_tags(actor);
    if(!actor.can_launch())return false;
    const bool airborne=actor.detached();
    const bool started=air_jump_gate().decide(tags)==Admission::start;
    const bool admitted=airborne?started:jump_charge_gate(actor).decide(tags)==Admission::start;
    actor.jump_motion.command(actor,gamekit::movement::JumpInput::press,started,ctx_.config_.jump_hold_max_s,
                           ctx_.config_.jump_min_speed,ctx_.config_.jump_speed);
    return admitted;
}

bool LocomotionActions::jump(ActorRuntime& actor) {
    if(!actor.can_launch())return false;
    const auto admission=jump_gate(actor).decide(queries_.actor_tags(actor));
    const bool started=admission!=Admission::reject&&!actor.detached()&&!actor.jump_motion.air_jump_press_;
    actor.jump_motion.command(actor,gamekit::movement::JumpInput::release,admission!=Admission::reject,ctx_.config_.jump_hold_max_s,
                           ctx_.config_.jump_min_speed,ctx_.config_.jump_speed);
    if(admission==Admission::interrupt)abilities_.cancel_attack(actor);
    return started;
}

CommandGate LocomotionActions::dodge_gate(const ActorRuntime& actor,uint32_t kind) const {
    if(queries_.switching(actor))return {};
    // 两种闪避共用一个槽。后半段、空中、硬直或已在闪避时，等待当前动作完成。
    auto gate=actor.state.arbitration_gate(ctx_.action_policies_.evade,actor.state.body().timeline.active(),queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_DODGE),true,
        action_tags::attacking|action_tags::evading,NAUTILUS_CANCEL_DODGE);
    gate.reject_tags|=action_tags::switching;
    gate.reject_tags|=action_tags::guard_input|action_tags::crouch_input;
    const double cost=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_stamina:ctx_.config_.dodge_stamina;
    return ctx_.stamina_gate(gate,actor,cost);
}

bool LocomotionActions::dodge(ActorRuntime& actor, uint32_t kind,std::optional<Vec3> direction) {
    const auto gate=dodge_gate(actor,kind);
    const auto admission=gate.decide(queries_.actor_tags(actor));
    if(admission==Admission::reject)return false;
    if(admission==Admission::buffer){
        return actor.state.body().buffer.offer(ActorCommand{kind,0,direction,actor.id},ctx_.action_policies_.evade.priority);
    }
    if(!ctx_.spend_stamina(actor,gate.cost))return false;
    // 成功开始才扣体力；已提交伤害保留，剩余命中与连击全部取消。
    abilities_.cancel_attack(actor);actor.state.body().buffer.clear();
    const auto intended=direction?(dot(*direction,*direction)>0?*direction:scale(actor.pose.f,-1)):actor.pose.f;
    actor.control->dodge_direction_=ctx_.spatial_.project(actor.pose,intended);
    // 位移方向与业务朝向完全分离；翻滚的临时转身仅由表现层处理。
    const double duration=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_duration_s:ctx_.config_.dodge_duration_s;
    // 本次动作固定使用起手时的参数，热调从下一次起手生效。
    actor.control->dodge_distance_m_=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_distance_m:ctx_.config_.dodge_distance_m;
    actor.control->dodge_invulnerable_s_=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_invulnerable_s:ctx_.config_.dodge_invulnerable_s;
    if(kind!=NAUTILUS_STEP_EVADE)actor.control->dodge_curve_=ctx_.config_.dodge_curve;
    require(actor.start_action({kind,0,direction,actor.id},duration,ctx_.action_policies_.evade,queries_.actor_tags(actor)),"start evade timeline");
    return true;
}

CommandGate LocomotionActions::jump_charge_gate(const ActorRuntime& actor) const {
    if(!actor.can_launch()||actor.status.guard_stun>0||queries_.buffered_dodge(actor)||!queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_JUMP))return {};
    return {{0,action_tags::grounded,action_tags::evading|action_tags::guard_input|action_tags::crouch_input},Admission::start,
        Admission::reject,action_tags::air_jump_press,action_tags::attacking,NAUTILUS_CANCEL_JUMP};
}

void LocomotionActions::tick_jump_charge(ActorRuntime& actor,double dt) {
    // 地面按住只累计蓄力，松开命令在上面的动作处理阶段消费此前的时间。
    actor.jump_motion.tick(actor.can_launch()&&(actor.control->flags_&NAUTILUS_INPUT_JUMP_HELD)&&
        jump_charge_gate(actor).decide(queries_.actor_tags(actor))==Admission::start,dt,ctx_.config_.jump_hold_max_s);
}
}
