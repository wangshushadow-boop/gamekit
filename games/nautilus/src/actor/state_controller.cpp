#include "nautilus/actor/state_controller.hpp"
#include "nautilus/actor/actor_runtime.hpp"
namespace nautilus {
CommandGate StateController::start_gate(uint32_t action,double duration,const ActionRule& rule) const noexcept{
    if(!groups_.can_start(index(rule.group),action,duration,{},0))return {};
    const auto body=action_tags::attacking|action_tags::evading;
    const auto equipment=action_tags::switching;
    const auto occupied=groups_.exclusive(0,1)?body|equipment:rule.group==ActionGroup::body?body:equipment;
    return {rule,Admission::start,Admission::reject,0,occupied};
}
bool StateController::can_start(uint32_t action,double duration,const ActionRule& rule,gamekit::action::Tags tags) const noexcept{
    return start_gate(action,duration,rule).decide(tags)==Admission::start;
}
bool StateController::start(const ActorCommand& command,double duration,const ActionRule& rule,gamekit::action::Tags tags) noexcept{
    return groups_.start(index(rule.group),command.kind,duration,rule,tags,rule.granted_tags);
}
CommandGate StateController::arbitration_gate(const ActionRule& rule,bool conflict,bool cancel_allowed,bool may_buffer,
    gamekit::action::Tags occupied,uint32_t cancel_action) const noexcept{
    const auto blocked=may_buffer?Admission::buffer:Admission::reject;
    if(rule.group!=ActionGroup::none&&groups_.occupied_elsewhere(index(rule.group)))return {rule,blocked,blocked,action_tags::dead};
    return {rule,conflict?CommandGate::conflict_result(cancel_allowed,blocked):Admission::start,blocked,action_tags::dead,occupied,cancel_action};
}
StateView StateController::view(const ActorRuntime& actor,const StateContext& context) const noexcept{
    namespace tag=action_tags;
    StateView out;
    out.lifecycle=actor.id&&actor.mode!=NAUTILUS_REST?tag::alive:tag::dead;
    const bool detached=actor.detached(),supported=actor.supported();
    out.locomotion=tag::locomotion(supported,detached,false);
    if(actor.control){
        const auto& input=*actor.control;
        out.locomotion=tag::locomotion(supported,detached,input.walk_||input.steer_);
        out.input=tag::input(input.flags_,context.guard_input)|tag::jump_input(actor.jump_motion.air_jump_ready_,actor.jump_motion.air_jump_press_);
    }else if(actor.mode==NAUTILUS_CHASE||actor.mode==NAUTILUS_RETURN||actor.mode==NAUTILUS_FLEE||body().timeline.id()==innate_contact_action)
        out.locomotion|=tag::moving;
    const auto stance=tag::stance(actor.stance_);
    out.locomotion|=stance&(tag::sprinting|tag::crouch_pose);
    out.action|=stance&tag::guard_pose;
    const auto& t=body().timeline;
    // 兼容既有攻击结束帧：已完成的攻击不再阻塞移动；满蓄力仍占用动作组。
    out.action|=tag::body(t.id(),t.complete());
    if(t.id()==innate_windup_action||t.id()==innate_contact_action)out.action|=tag::attacking;
    if(t.id()==innate_windup_action)out.action|=tag::charging;
    if(context.armed)out.equipment|=tag::armed;
    if(context.guard_capable)out.equipment|=tag::guard_capable;
    if(context.projectile_capable)out.equipment|=tag::projectile_capable;
    if(equipment().timeline.active())out.equipment|=tag::switching;
    out.effect=actor.status.tags();
    if(context.dodge_invulnerable)out.effect|=tag::invulnerable;
    if(t.id()==innate_interrupted_action)out.effect|=tag::staggered;
    if(t.id()==innate_contact_action)out.effect|=tag::poise_boosted;
    if(context.movement_restricted)out.locomotion|=tag::movement_restricted;
    out.action|=granted_tags();
    if(out.lifecycle==tag::dead){out.action=out.input=out.equipment=out.effect=0;}
    return out;
}
}
