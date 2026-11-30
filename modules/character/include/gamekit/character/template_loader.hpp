#pragma once
#include "character_types.hpp"
#include <filesystem>

namespace gamekit::character {
// 只解析和校验配置，不创建角色；错误时可返回中文诊断。
Result<CharacterDefinition> load_template(const std::filesystem::path& path,
                                           std::string* diagnostic = nullptr);
}
