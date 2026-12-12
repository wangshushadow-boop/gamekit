#include "nautilus/controllers/player_controller.hpp"
namespace nautilus {
nautilus_error ActorInputController::submit(ActorRuntime& actor,int32_t walk,int32_t steer,uint32_t flags,uint32_t action,ActorId locked_id){
    if(!actor.id)return NAUTILUS_INVALID_ARGUMENT;
    if(!actor.present()||actor.behavior.mode==NAUTILUS_REST)return NAUTILUS_DENIED;
    if(walk<-1||walk>1||steer<-1||steer>1||flags>63||(action!=actor_switch_command&&action!=actor_cancel_ability_command&&action>NAUTILUS_DODGE_FORWARD&&(action<NAUTILUS_HEAVY_ATTACK||action>NAUTILUS_SECONDARY_HEAVY_ATTACK)))return NAUTILUS_INVALID_ARGUMENT;
    actor.ensure_input();auto& state=*actor.control;
    if(action&&state.actions_.size()>=64)return NAUTILUS_QUEUE_FULL;
    if(action)state.actions_.push_back({action,locked_id,{},actor.id});
    state.movement_.reset();
    state.walk_=walk;state.steer_=steer;state.flags_=flags;return NAUTILUS_OK;
}
nautilus_error ActorInputController::submit_motion(ActorRuntime& actor,Vec3 movement,Vec3 facing,uint32_t flags,uint32_t action,
                                                   ActorId target,bool update_continuous){
    if(!actor.present()||!valid_input_direction(movement)||!valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    if(actor.behavior.mode==NAUTILUS_REST)return NAUTILUS_DENIED;
    actor.ensure_input();
    if(!update_continuous){
        if(!action)return NAUTILUS_DENIED;
        auto& input=*actor.control;
        const auto saved=input.movement_;
        const auto rc=submit(actor,input.walk_,input.steer_,input.flags_,action,target);
        input.movement_=saved;
        if(rc==NAUTILUS_OK&&(action==NAUTILUS_DODGE_FORWARD||action==NAUTILUS_STEP_EVADE))
            input.actions_.back().dodge_direction=movement;
        return rc;
    }
    const auto rc=submit(actor,dot(movement,movement)>0,0,flags,action,target);
    if(rc==NAUTILUS_OK)set_motion(actor,movement,facing,action);
    return rc;
}

void ActorInputController::set_motion(ActorRuntime& actor,Vec3 movement,Vec3 facing,uint32_t action){
    if(!actor.control)return;
    auto& state=*actor.control;
    state.movement_=movement;state.facing_=facing;
    if((action==NAUTILUS_DODGE_FORWARD||action==NAUTILUS_STEP_EVADE)&&!state.actions_.empty()&&state.actions_.back().kind==action)
        state.actions_.back().dodge_direction=movement;
}
}
