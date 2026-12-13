#pragma once

#include "nautilus/ecs/systems/motion_policy.hpp"
#include "nautilus/scene_types.hpp"

namespace nautilus { struct ActorRuntime; }

namespace nautilus::business::simulation::motion {

struct MotionView {
    SceneKind frame;
    Pose pose;
    Vec3 frame_offset_m,frame_velocity_mps;
    MotionSupport support;
    uint64_t tick;
};

MotionView surface_view(const MotionBodyState& actor,uint64_t tick)noexcept;

// 仅在当前步借用。碰撞只改运动组件，预测副本没有本地角色索引。
struct CollisionFacts {
    void* user;
    bool (*resolve)(void*,ActorRuntime&,const MotionStep&,double);
    void (*update_index)(void*,const ActorRuntime&)=nullptr;
};

MotionResult submit_motion(ActorRuntime&,const MotionStep&,double dt,const CollisionFacts&);

bool step_motion(MotionState&,ActorMotionInput,PushMotion&,Steering*,const MotionPort&,const ActorSpatialRules&,double dt);
void prepare_facing(MotionState&,const AttackMotionFacts&,const MotionPort&,const ActorSpatialRules&,double dt);
void finish_facing(MotionState&,const AttackMotionFacts&,const MotionPort&,const ActorSpatialRules&,double previous,double elapsed);

} // namespace nautilus::business::simulation::motion
