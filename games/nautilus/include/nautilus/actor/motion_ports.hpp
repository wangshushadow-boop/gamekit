#pragma once
#include "nautilus/actor/action_motion.hpp"
#include "nautilus/actor/state_tags.hpp"
#include "gamekit/movement/controller.hpp"
namespace nautilus {
using gamekit::movement::ActorSpatialRules;
using gamekit::movement::SpatialRelation;
using gamekit::movement::SpatialFrame;
using gamekit::movement::MotionContact;
using gamekit::movement::MotionSupport;
using gamekit::movement::JumpMotionState;
using gamekit::movement::MotionBodyState;
using gamekit::movement::MotionTarget;
using gamekit::movement::MotionStep;
using gamekit::movement::MotionSource;
using gamekit::movement::MotionContribution;
using gamekit::movement::MotionFeedback;
using gamekit::movement::MotionIntent;
using gamekit::movement::AttackMotionFacts;
using gamekit::movement::ActorMotionInput;
using gamekit::movement::DodgeMotion;
using gamekit::movement::action_direction;
struct ActorRuntime;
struct ActorMotionFacts {double walk_speed=0,environment_scale=1;};
struct ActorMotionPort {
    void* user=nullptr;
    ActorMotionFacts (*facts)(void*,const ActorRuntime&)=nullptr;
    double (*adjust_speed)(void*,Pose,double)=nullptr;
    bool (*submit)(void*,ActorRuntime&,const MotionStep&,double)=nullptr;
};
}
