#pragma once

#include "loadout.hpp"
#include <unordered_map>

namespace gamekit::equipment {
struct EquipmentState {
    std::vector<std::string> slots;
    std::unordered_map<OwnerId, Loadout> owners;
    bool operator==(const EquipmentState&) const = default;
};
}
