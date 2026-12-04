#include "nautilus/controllers/player_controller.hpp"
namespace nautilus {
nautilus_error ActorInputController::submit(ActorRuntime& actor,int32_t walk,int32_t steer,uint32_t flags,uint32_t action,ActorId locked_id){
    if(!actor.control||!actor.id)return NAUTILUS_INVALID_ARGUMENT;
    auto& state=*actor.control;
    if(walk<-1||walk>1||steer<-1||steer>1||flags>63||(action!=actor_switch_command&&action!=actor_cancel_ability_command&&action>NAUTILUS_DODGE_FORWARD&&(action<NAUTILUS_HEAVY_ATTACK||action>NAUTILUS_SECONDARY_HEAVY_ATTACK)))return NAUTILUS_INVALID_ARGUMENT;
    if(action&&state.actions_.size()>=64)return NAUTILUS_QUEUE_FULL;
    if(action)state.actions_.push_back({action,locked_id,{},actor.id});
    state.movement_.reset();
    state.walk_=walk;state.steer_=steer;state.flags_=flags;return NAUTILUS_OK;
}
void ActorInputController::set_motion(ActorRuntime& actor,Vec3 movement,Vec3 facing,uint32_t action){
    if(!actor.control)return;
    auto& state=*actor.control;
    state.movement_=movement;state.facing_=facing;
    if((action==NAUTILUS_DODGE_FORWARD||action==NAUTILUS_STEP_EVADE)&&!state.actions_.empty()&&state.actions_.back().kind==action)
        state.actions_.back().dodge_direction=movement;
}
}
