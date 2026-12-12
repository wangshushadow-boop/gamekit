#pragma once

#include "modifier.hpp"
#include <cstdint>
#include <vector>

namespace gamekit::equipment {
struct EquipmentDefinition {
    std::uint32_t schema_version = 1;
    std::string id;
    std::string item_definition_id;
    std::string slot;
    std::vector<EquipmentModifier> modifiers;
};

bool valid_definition(const EquipmentDefinition& definition);
}
