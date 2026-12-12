#pragma once
#include "types.hpp"
#include <string>
#include <vector>

namespace gamekit::character {
enum class ModifierOperation {add,multiply};

struct Modifier {
    std::string source_id;
    std::string attribute;
    ModifierOperation operation=ModifierOperation::add;
    float value=0;
};

// 一次替换一个来源的所有修正，空列表表示移除。
struct ModifierUpdate {
    CharacterId id=0;
    std::string source_id;
    std::vector<Modifier> modifiers;
};
}
