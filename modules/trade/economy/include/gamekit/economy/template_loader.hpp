#pragma once

#include "market.hpp"
#include <filesystem>

namespace YAML { class Node; }
namespace gamekit::economy {
// 供组合配置复用文件加载器的校验逻辑，解析失败抛出异常。
MarketDefinition parse_template(const YAML::Node& root);
Result<MarketDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
