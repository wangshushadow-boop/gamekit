#pragma once

#include "gamekit/inventory/container.hpp"
#include "gamekit/inventory/transaction.hpp"

namespace gamekit::inventory::detail {
using Bag = InventorySnapshot;
using Iterator = std::vector<ItemInstance>::iterator;

constexpr std::uint64_t weight(std::uint32_t quantity, std::uint32_t unit_weight_g) noexcept {
    return std::uint64_t{quantity} * unit_weight_g;
}

Iterator find_item(Bag& bag, ItemId id);
Iterator find_slot(Bag& bag, std::uint32_t slot);
std::uint32_t free_slot(const Bag& bag);

// 以下操作只修改事务副本。新堆用编号 0 占位，提交时统一发号。
Result<ItemInstance*> place(Bag& bag, const ItemDefinition& definition, std::uint32_t quantity,
                            ItemId id, StackPolicy policy, std::uint32_t slot = UINT32_MAX);
InventoryError take(Bag& bag, Iterator item, const ItemDefinition& definition, std::uint32_t quantity);
InventoryError combine(Bag& source, Iterator from, Bag& target, Iterator to, const ItemDefinition& definition);
}
