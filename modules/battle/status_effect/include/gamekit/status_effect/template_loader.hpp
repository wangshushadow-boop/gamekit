#pragma once

#include "definition.hpp"
#include <filesystem>

namespace gamekit::status_effect {
// 加载单份效果定义。文件不可读、字段或取值非法时抛出 std::runtime_error。
EffectDefinition load_template(const std::filesystem::path& path);
}
