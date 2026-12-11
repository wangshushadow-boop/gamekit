#include "nautilus/actor/state_controller.hpp"
#include "nautilus/actor/actor_runtime.hpp"
namespace nautilus {
StateController::Snapshot StateController::snapshot()const{
    auto capture=[](const Slot& slot){
        SlotSnapshot result{slot.controller.timeline.snapshot(),
            slot.serial==slot.controller.timeline.serial()?slot.grants:gamekit::action::Tags{0},{}};
        if(const auto* entry=slot.controller.buffer.peek())result.buffered=*entry;
        return result;
    };
    return {capture(body_),capture(equipment_)};
}
bool StateController::restore(const Snapshot& snapshot){
    auto load=[](Slot& slot,const SlotSnapshot& data){
        if(!slot.controller.timeline.restore(data.timeline))return false;
        slot.grants=data.grants;slot.serial=data.timeline.serial;
        if(data.buffered)slot.controller.buffer.offer(data.buffered->payload,data.buffered->priority);
        return true;
    };
    Slot body,equipment;
    if(!load(body,snapshot.body)||!load(equipment,snapshot.equipment)||
       (rules_.body_equipment_exclusive&&body.controller.timeline.active()&&equipment.controller.timeline.active()))return false;
    body_=std::move(body);equipment_=std::move(equipment);return true;
}
bool StateController::other_conflicts(ActionGroup group) const noexcept{
    return rules_.body_equipment_exclusive&&
        ((group==ActionGroup::body&&equipment().timeline.active())||
         (group==ActionGroup::equipment&&body().timeline.active()));
}
CommandGate StateController::start_gate(uint32_t action,double duration,const ActionRule& rule) const noexcept{
    if(rule.group==ActionGroup::none||other_conflicts(rule.group)||!slot(rule.group).controller.timeline.can_start(action,duration,{},0))return {};
    const auto body=action_tags::attacking|action_tags::evading;
    const auto equipment=action_tags::switching;
    const auto occupied=rules_.body_equipment_exclusive?body|equipment:rule.group==ActionGroup::body?body:equipment;
    return {rule,Admission::start,Admission::reject,0,occupied};
}
bool StateController::can_start(uint32_t action,double duration,const ActionRule& rule,gamekit::action::Tags tags) const noexcept{
    return start_gate(action,duration,rule).decide(tags)==Admission::start;
}
bool StateController::start(const ActorCommand& command,double duration,const ActionRule& rule,gamekit::action::Tags tags) noexcept{
    if(!can_start(command.kind,duration,rule,tags))return false;
    auto& target=slot(rule.group);
    if(!target.controller.timeline.start(command.kind,duration,rule,tags))return false;
    target.grants=rule.granted_tags;target.serial=target.controller.timeline.serial();
    return true;
}
CommandGate StateController::arbitration_gate(const ActionRule& rule,bool conflict,bool cancel_allowed,bool may_buffer,
    gamekit::action::Tags occupied,uint32_t cancel_action) const noexcept{
    const auto blocked=may_buffer?Admission::buffer:Admission::reject;
    if(other_conflicts(rule.group))return {rule,blocked,blocked,action_tags::dead};
    return {rule,conflict?CommandGate::conflict_result(cancel_allowed,blocked):Admission::start,blocked,action_tags::dead,occupied,cancel_action};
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
