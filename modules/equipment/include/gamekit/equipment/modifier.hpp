#pragma once

#include <string>

namespace gamekit::equipment {
enum class ModifierOperation { add, multiply };

// 仅描述修正项，属性名称与实际计算由宿主解释。
struct EquipmentModifier {
    std::string attribute;
    ModifierOperation operation = ModifierOperation::add;
    float value = 0;
};
}
