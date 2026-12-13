#pragma once

#include "item.hpp"
#include <vector>

namespace gamekit::inventory {
struct InventoryCapacity {
    InventoryId id = 0;
    std::uint32_t max_slots = 0;
    std::uint64_t max_weight_g = 0;
};

// 查询返回独立副本，格号与 items 中的排列顺序无关。
struct InventorySnapshot {
    InventoryId id = 0;
    std::uint32_t max_slots = 0;
    std::uint64_t max_weight_g = 0;
    std::uint64_t weight_g = 0;
    std::vector<ItemInstance> items;

    const ItemInstance* find_item(ItemId item) const & noexcept;
    const ItemInstance* find_item(ItemId item) const && = delete;
    bool can_stack(const ItemDefinition& definition) const noexcept;
};
}
