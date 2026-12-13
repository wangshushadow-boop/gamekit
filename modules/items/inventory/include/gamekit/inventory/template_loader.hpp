#pragma once
#include "item.hpp"
#include <filesystem>
namespace YAML { class Node; }
namespace gamekit::inventory {
// 供组合配置复用文件加载器的校验逻辑，解析失败抛出异常。
ItemDefinition parse_template(const YAML::Node& root);
Result<ItemDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
