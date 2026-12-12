#include "nautilus/ecs/components/state_controller.hpp"
#include "nautilus/ecs/components/actor_runtime.hpp"
namespace nautilus {
StateView StateController::view(const ActorRuntime& actor,const StateContext& context) const noexcept{
    namespace tag=action_tags;
    StateView out;
    out.lifecycle=actor.id&&actor.behavior.mode!=NAUTILUS_REST?tag::alive:tag::dead;
    const bool detached=actor.detached(),supported=actor.supported();
    out.locomotion=tag::locomotion(supported,detached,false);
    if(actor.control){
        const auto& input=*actor.control;
        out.locomotion=tag::locomotion(supported,detached,input.walk_||input.steer_);
        out.input=tag::input(input.flags_,context.guard_input)|tag::jump_input(actor.jump_motion.air_jump_ready_,actor.jump_motion.air_jump_press_);
    }else if(actor.behavior.mode==NAUTILUS_CHASE||actor.behavior.mode==NAUTILUS_RETURN||actor.behavior.mode==NAUTILUS_FLEE||body().id()==innate_contact_action)
        out.locomotion|=tag::moving;
    const auto stance=tag::stance(actor.action.stance_);
    out.locomotion|=stance&(tag::sprinting|tag::crouch_pose);
    out.action|=stance&tag::guard_pose;
    const auto& t=body();
    // 完成帧允许恢复移动，满蓄力仍占用动作组。
    out.action|=tag::body(t.id(),t.complete());
    if(t.id()==innate_windup_action||t.id()==innate_contact_action)out.action|=tag::attacking;
    if(t.id()==innate_windup_action)out.action|=tag::charging;
    if(context.armed)out.equipment|=tag::armed;
    if(context.guard_capable)out.equipment|=tag::guard_capable;
    if(context.projectile_capable)out.equipment|=tag::projectile_capable;
    if(equipment().active())out.equipment|=tag::switching;
    out.effect=actor.reaction.effects.tags();
    if(context.dodge_invulnerable)out.effect|=tag::invulnerable;
    if(t.id()==innate_interrupted_action)out.effect|=tag::staggered;
    if(t.id()==innate_contact_action)out.effect|=tag::poise_boosted;
    if(context.movement_restricted)out.locomotion|=tag::movement_restricted;
    out.action|=granted_tags();
    if(out.lifecycle==tag::dead){out.action=out.input=out.equipment=out.effect=0;}
    return out;
}
}
