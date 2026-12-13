#pragma once
#include "nautilus/game_host.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus::lan {
// 宿主收回所有场景写权限后调用。
YAML::Node debug_runtime(GameHost& world,const YAML::Node& request);
}
