#include "nautilus/nautilus_api.h"
#include "nautilus/rules/action_motion.hpp"
// 非物理原生构建只报告能力不可用；没有模拟降级实现。
extern "C" {
uint32_t nautilus_motion_available(void){return 0;}
double nautilus_motion_step_seconds(void){return nautilus::motion_step_s;}
nautilus_error nautilus_motion_scene_create(double,double,const nautilus_terrain_sample*,uint32_t,
    const nautilus_motion_obstacle*,uint32_t,const nautilus_motion_obstacle*,uint32_t,nautilus_motion_scene** out){
    if(out)*out=nullptr;return NAUTILUS_DENIED;
}
void nautilus_motion_scene_destroy(nautilus_motion_scene*){}
nautilus_error nautilus_motion_scene_world(nautilus_motion_scene*,const nautilus_motion_obstacle*,uint32_t,
    const nautilus_motion_collider*,uint32_t,const uint8_t*,uint32_t){return NAUTILUS_DENIED;}
nautilus_error nautilus_motion_scene_load_rules(nautilus_motion_scene*,const char*,uint64_t){return NAUTILUS_DENIED;}
nautilus_error nautilus_motion_scene_restore_actor(nautilus_motion_scene*,uint64_t,const char*){return NAUTILUS_DENIED;}
nautilus_error nautilus_motion_scene_actor_input(nautilus_motion_scene*,nautilus_vec3,nautilus_vec3,uint32_t,uint32_t,uint64_t,uint64_t,uint32_t){return NAUTILUS_DENIED;}
nautilus_error nautilus_motion_scene_actor_aim(nautilus_motion_scene*,nautilus_vec3,nautilus_vec3){return NAUTILUS_DENIED;}
nautilus_error nautilus_motion_scene_actor_results(nautilus_motion_scene*,nautilus_action_result*,uint32_t,uint32_t* written){if(written)*written=0;return NAUTILUS_DENIED;}
nautilus_error nautilus_motion_scene_actor_frame(nautilus_motion_scene*,nautilus_motion_state*,nautilus_actor_combat_frame*){return NAUTILUS_DENIED;}
nautilus_error nautilus_motion_scene_actor_step(nautilus_motion_scene*,nautilus_motion_state*,nautilus_actor_combat_frame*){return NAUTILUS_DENIED;}
}
