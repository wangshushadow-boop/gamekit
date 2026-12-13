#pragma once
#include "definition.hpp"
#include "slot.hpp"
#include "types.hpp"
#include <filesystem>
namespace YAML { class Node; }
namespace gamekit::equipment {
// 供组合配置复用文件加载器的校验逻辑，解析失败抛出异常。
Layout parse_layout(const YAML::Node& root);
EquipmentDefinition parse_template(const YAML::Node& root);
Result<Layout> load_layout(const std::filesystem::path& path, std::string* diagnostic = nullptr);
Result<EquipmentDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
