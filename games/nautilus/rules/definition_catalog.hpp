#pragma once
#include <yaml-cpp/yaml.h>
#include <string_view>

namespace nautilus {
// 同一目标集合共享 ID 空间。仅返回具体定义，保持原有顺序。
YAML::Node resolve_definitions(const YAML::Node& rows,std::string_view collection);
}
