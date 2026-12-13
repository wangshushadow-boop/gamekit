#include "gamekit/equipment/definition.hpp"
#include "gamekit/equipment/slot.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string_view>
#include <unordered_set>

namespace gamekit::equipment {
namespace {
bool identifier(std::string_view id) {
    return !id.empty() && id.size() <= 63 && std::ranges::all_of(id, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
    });
}
}

bool valid_layout(const Layout& layout) {
    if (layout.empty() || layout.size() > UINT32_MAX) return false;
    std::unordered_set<std::string_view> names;
    for (const auto& slot : layout) {
        if (!identifier(slot.name) || !names.insert(slot.name).second || slot.categories.empty()) return false;
        std::unordered_set<std::string_view> categories;
        for (const auto& category : slot.categories)
            if (!identifier(category) || !categories.insert(category).second) return false;
    }
    return true;
}

bool valid_definition(const EquipmentDefinition& d) {
    if (d.schema_version != 1 || !identifier(d.id) || !identifier(d.item_definition_id) ||
        !identifier(d.slot)) return false;
    std::set<std::pair<std::string_view, ModifierOperation>> keys;
    for (const auto& m : d.modifiers) {
        if (!identifier(m.attribute) || !std::isfinite(m.value) ||
            (m.operation != ModifierOperation::add && m.operation != ModifierOperation::multiply) ||
            (m.operation == ModifierOperation::multiply && m.value < 0) ||
            !keys.emplace(m.attribute, m.operation).second) return false;
    }
    return true;
}
}
