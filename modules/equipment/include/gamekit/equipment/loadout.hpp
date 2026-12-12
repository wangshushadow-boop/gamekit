#pragma once

#include "types.hpp"
#include <string>
#include <vector>

namespace gamekit::equipment {
struct Equipped {
    ItemId item = 0;
    std::string item_definition_id;
    bool operator==(const Equipped&) const = default;
};

using Loadout = std::vector<Equipped>;
enum class Operation { equip, swap, unequip };
}
