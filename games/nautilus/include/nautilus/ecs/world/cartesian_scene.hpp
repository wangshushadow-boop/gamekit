#pragma once
#include "nautilus/ecs/world/scene_runtime.hpp"

namespace nautilus {
struct CartesianControl {
    uint64_t ack;
    double speed_mps;
    Vec3 movement;
};
CartesianControl cartesian_control(const SceneRuntime& scene,uint64_t session);
nautilus_error step_cartesian(SceneKind kind,double speed_mps,Vec3 movement,Vec3 facing,CartesianPose& pose)noexcept;
std::unique_ptr<SceneRuntime> make_cartesian_scene(SceneKind kind,const std::filesystem::path& root,ItemIds ids);
}
