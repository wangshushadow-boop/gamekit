#include "nautilus/ecs/world/cartesian_scene.hpp"

extern "C" nautilus_error nautilus_cartesian_step(uint32_t kind,double speed_mps,
    nautilus_vec3 movement,nautilus_vec3 facing,nautilus_vec3* position,nautilus_vec3* forward){
    if(!position||!forward||position==forward)return NAUTILUS_INVALID_ARGUMENT;
    nautilus::CartesianPose pose{*position,*forward};
    const auto result=nautilus::step_cartesian(static_cast<nautilus::SceneKind>(kind),speed_mps,movement,facing,pose);
    if(result!=NAUTILUS_OK)return result;
    *position=pose.position;
    *forward=pose.forward;
    return NAUTILUS_OK;
}
