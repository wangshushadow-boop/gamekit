#include "nautilus/ecs/systems/action/locomotion_actions.hpp"
#include "nautilus/rules/action_motion.hpp"
#include <stdexcept>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
}
Admission LocomotionActions::jump_admission(const ActorRuntime& actor) const {
    const auto tags = queries_.actor_tags(actor);
    if (queries_.buffered_dodge(actor) || (tags & (action_tags::dead | action_tags::air_jump_press)))
        return Admission::reject;
    auto conflict = Conflict::none;
    if (queries_.attack_remaining(actor) > 0)
        conflict = queries_.can_cancel_attack(actor, NAUTILUS_CANCEL_JUMP) ? Conflict::interruptible : Conflict::occupied;
    return ctx_.action_policies_.jump.decide(tags, conflict);
}

bool LocomotionActions::press_jump(ActorRuntime& actor) {
    const auto tags=queries_.actor_tags(actor);
    if(!actor.can_launch())return false;
    const bool airborne=actor.detached();
    auto rule = ctx_.action_policies_.air_jump;
    rule.required_tags |= action_tags::airborne | action_tags::air_jump_ready;
    const bool started = rule.permits(tags);
    const bool admitted = airborne ? started : can_charge_jump(actor, tags);
    actor.jump_motion.command(actor,JumpInput::press,started,ctx_.config_.jump_hold_max_s,
                           ctx_.config_.jump_min_speed,ctx_.config_.jump_speed);
    return admitted;
}

bool LocomotionActions::jump(ActorRuntime& actor) {
    if(!actor.can_launch())return false;
    const auto admission=jump_admission(actor);
    const bool started=admission!=Admission::reject&&!actor.detached()&&!actor.jump_motion.air_jump_press_;
    actor.jump_motion.command(actor,JumpInput::release,admission!=Admission::reject,ctx_.config_.jump_hold_max_s,
                           ctx_.config_.jump_min_speed,ctx_.config_.jump_speed);
    if(admission==Admission::interrupt)abilities_.cancel_attack(actor);
    return started;
}

Admission LocomotionActions::dodge_admission(const ActorRuntime& actor) const {
    const auto tags = queries_.actor_tags(actor);
    if (tags & (action_tags::switching | action_tags::guard_input | action_tags::crouch_input))
        return Admission::reject;
    // 空中、硬直或错过取消窗口时允许缓存，取出时重新判断并扣费。
    const auto current = actor.action.state.body().id();
    const bool interruptible = (current == NAUTILUS_PRIMARY_ACTION || current == NAUTILUS_ATTACK_PRESS) &&
                               queries_.can_cancel_attack(actor, NAUTILUS_CANCEL_DODGE);
    return actor.action.state.decide(ctx_.action_policies_.evade, tags, interruptible, BufferMode::when_blocked);
}

bool LocomotionActions::dodge(ActorRuntime& actor, uint32_t kind,std::optional<Vec3> direction) {
    const auto admission = dodge_admission(actor);
    if(admission==Admission::reject)return false;
    if(admission==Admission::buffer){
        return actor.action.state.buffer_command(ActorCommand{kind,0,direction,actor.id},ctx_.action_policies_.evade.priority);
    }
    const double cost = kind == NAUTILUS_STEP_EVADE ? ctx_.config_.step_dodge_stamina : ctx_.config_.dodge_stamina;
    if (!ctx_.spend_stamina(actor, cost)) return false;
    // 成功开始才扣体力；已提交伤害保留，剩余命中与连击全部取消。
    abilities_.cancel_attack(actor);actor.action.state.clear_buffer();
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

bool LocomotionActions::can_charge_jump(const ActorRuntime& actor, gamekit::action::Tags tags) const {
    constexpr gamekit::action::Policy charge{0, action_tags::grounded,
        action_tags::evading | action_tags::guard_input | action_tags::crouch_input | action_tags::air_jump_press};
    return actor.can_launch() && !actor.reaction.effects.contains(timed::guard_stun) && !queries_.buffered_dodge(actor) &&
           queries_.can_cancel_attack(actor, NAUTILUS_CANCEL_JUMP) && charge.permits(tags);
}

void LocomotionActions::tick_jump_charge(ActorRuntime& actor,double dt) {
    // 地面按住只累计蓄力，松开命令在上面的动作处理阶段消费此前的时间。
    actor.jump_motion.tick((actor.control->flags_&NAUTILUS_INPUT_JUMP_HELD)&&
        can_charge_jump(actor, queries_.actor_tags(actor)),dt,ctx_.config_.jump_hold_max_s);
}
}
