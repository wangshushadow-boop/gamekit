#pragma once
#include "nautilus/rules/action_motion.hpp"
#include "nautilus/rules/state_tags.hpp"
#include "nautilus/ecs/systems/motion_policy.hpp"
namespace nautilus {
struct ActorRuntime;
struct ActorMotionFacts {double walk_speed=0,environment_scale=1;};
struct ActorMotionPort {
    void* user=nullptr;
    ActorMotionFacts (*facts)(void*,const ActorRuntime&)=nullptr;
    double (*adjust_speed)(void*,Pose,double)=nullptr;
    MotionResult (*submit)(void*,ActorRuntime&,const MotionStep&,double)=nullptr;
};
}
