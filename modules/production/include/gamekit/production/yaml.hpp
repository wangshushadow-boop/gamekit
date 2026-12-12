#pragma once

#include "recipe.hpp"

namespace YAML { class Node; }

namespace gamekit::production {
// 可选 YAML 适配层，允许宿主在自己的目录中嵌入同一份配方格式。
Recipe parse_recipe(const YAML::Node& node);
}
