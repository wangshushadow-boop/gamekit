#pragma once
#include "definition.hpp"
#include <filesystem>

namespace YAML { class Node; }

namespace gamekit::character {
// 只解析和校验配置，不创建角色；错误时可返回中文诊断。
Result<CharacterDefinition> parse_template(const YAML::Node& root,
                                            std::string* diagnostic = nullptr);
Result<CharacterDefinition> load_template(const std::filesystem::path& path,
                                           std::string* diagnostic = nullptr);
}
