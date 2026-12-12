#pragma once
#include "nautilus/ecs/world/scene_runtime.hpp"

namespace nautilus {
std::unique_ptr<SceneRuntime> make_cartesian_scene(SceneKind kind,const std::filesystem::path& root,ItemIds ids);
}
