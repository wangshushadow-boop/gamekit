#include "nautilus/actor/state_controller.hpp"
#include "nautilus/actor/actor_runtime.hpp"
namespace nautilus {
bool StateController::other_conflicts(ActionGroup group) const noexcept{
    return rules_.body_equipment_exclusive&&
        ((group==ActionGroup::body&&equipment().timeline.active())||
         (group==ActionGroup::equipment&&body().timeline.active()));
}
bool StateController::can_start(uint32_t action,double duration,const ActionRule& rule,gamekit::action::Tags tags) const noexcept{
    return rule.group!=ActionGroup::none&&!other_conflicts(rule.group)&&
        slot(rule.group).controller.timeline.can_start(action,duration,rule,tags);
}
bool StateController::start(const ActorCommand& command,double duration,const ActionRule& rule,gamekit::action::Tags tags) noexcept{
    if(!can_start(command.kind,duration,rule,tags))return false;
    auto& target=slot(rule.group);
    if(!target.controller.timeline.start(command.kind,duration,rule,tags))return false;
    target.grants=rule.granted_tags;target.serial=target.controller.timeline.serial();
    return true;
}
Admission StateController::arbitrate(const ActionRule& rule,gamekit::action::Tags tags,bool conflict,bool cancel_allowed,bool may_buffer) const noexcept{
    if(!(tags&action_tags::alive))return Admission::reject;
    if(!rule.permits(tags)||other_conflicts(rule.group))return may_buffer?Admission::buffer:Admission::reject;
    if(!conflict)return Admission::start;
    if(cancel_allowed)return Admission::interrupt;
    return may_buffer?Admission::buffer:Admission::reject;
}
gamekit::action::Tags StateController::granted_tags() const noexcept{
    // 与动作实例序号绑定，完成、取消或复用时间线后旧标签自动失效。
    const auto active=[](const Slot& slot){
        const auto& t=slot.controller.timeline;
        return t.active()&&!t.complete()&&t.serial()==slot.serial?slot.grants:gamekit::action::Tags{0};
    };
    return active(body_)|active(equipment_);
}
StateView StateController::view(const ActorRuntime& actor,const StateContext& context) const noexcept{
    namespace tag=action_tags;
    StateView out;
    out.lifecycle=actor.id&&actor.mode!=NAUTILUS_REST?tag::alive:tag::dead;
    out.locomotion=actor.height_>0||actor.vertical_speed_!=0?tag::airborne:tag::grounded;
    if(actor.control){
        const auto& input=*actor.control;
        if(input.walk_||input.steer_)out.locomotion|=tag::moving;
        if(context.guard_capable&&(input.flags_&NAUTILUS_INPUT_SECONDARY)&&!(input.flags_&NAUTILUS_INPUT_BOW_AIM))out.input|=tag::guard_input;
        if(input.flags_&NAUTILUS_INPUT_CROUCH)out.input|=tag::crouch_input;
        if(input.flags_&NAUTILUS_INPUT_JUMP_HELD)out.input|=tag::jump_held;
    }else if(actor.mode==NAUTILUS_CHASE||actor.mode==NAUTILUS_RETURN||actor.mode==NAUTILUS_FLEE||actor.mode==NAUTILUS_CHARGE)
        out.locomotion|=tag::moving;
    if(actor.stance_==NAUTILUS_SPRINT)out.locomotion|=tag::sprinting;
    if(actor.stance_==NAUTILUS_CROUCH)out.locomotion|=tag::crouch_pose;
    if(actor.stance_==NAUTILUS_GUARD)out.action|=tag::guard_pose;
    const auto& t=body().timeline;
    // 兼容既有攻击结束帧：已完成的攻击不再阻塞移动；满蓄力仍占用动作组。
    if(t.id()==NAUTILUS_ATTACK_PRESS)out.action|=tag::attacking|tag::charging;
    if(t.id()==NAUTILUS_PRIMARY_ACTION&&!t.complete())out.action|=tag::attacking;
    if(t.id()==NAUTILUS_DODGE_FORWARD||t.id()==NAUTILUS_STEP_EVADE)out.action|=tag::evading;
    if(actor.mode==NAUTILUS_WINDUP||actor.mode==NAUTILUS_CHARGE)out.action|=tag::attacking;
    if(actor.mode==NAUTILUS_WINDUP)out.action|=tag::charging;
    if(context.armed)out.equipment|=tag::armed;
    if(context.guard_capable)out.equipment|=tag::guard_capable;
    if(context.projectile_capable)out.equipment|=tag::projectile_capable;
    if(equipment().timeline.active())out.equipment|=tag::switching;
    out.effect=actor.status.tags();
    if(context.dodge_invulnerable)out.effect|=tag::invulnerable;
    if(actor.mode==NAUTILUS_STUNNED)out.effect|=tag::staggered;
    if(actor.mode==NAUTILUS_CHARGE)out.effect|=tag::poise_boosted;
    if(context.movement_restricted)out.locomotion|=tag::movement_restricted;
    out.action|=granted_tags();
    if(out.lifecycle==tag::dead){out.action=out.input=out.equipment=out.effect=0;}
    return out;
}
}
