#include "container_ops.hpp"
#include <algorithm>

namespace gamekit::inventory {
const ItemInstance* InventorySnapshot::find_item(ItemId item) const & noexcept {
    const auto it = std::ranges::find(items, item, &ItemInstance::id);
    return it == items.end() ? nullptr : &*it;
}

bool InventorySnapshot::can_stack(const ItemDefinition& definition) const noexcept {
    return std::ranges::any_of(items, [&](const ItemInstance& item) {
        return item.definition_id == definition.id && item.quantity < definition.max_stack;
    });
}

namespace detail {
using E = InventoryError;

Iterator find_item(Bag& bag, ItemId id) {
    return std::ranges::find(bag.items, id, &ItemInstance::id);
}

Iterator find_slot(Bag& bag, std::uint32_t slot) {
    return std::ranges::find(bag.items, slot, &ItemInstance::slot_index);
}

// 首批空格一定在前 N 个位置以内，N 为放入后的堆数。无需按最大容量分配。
static std::vector<bool> occupied_slots(const Bag& bag, std::size_t size) {
    std::vector<bool> occupied(size);
    for (const auto& row : bag.items)
        if (row.slot_index < size) occupied[row.slot_index] = true;
    return occupied;
}

std::uint32_t free_slot(const Bag& bag) {
    if (bag.items.size() >= bag.max_slots) return UINT32_MAX;
    if (bag.items.empty()) return 0;
    const auto occupied = occupied_slots(bag, bag.items.size() + 1);
    return static_cast<std::uint32_t>(std::find(occupied.begin(), occupied.end(), false) - occupied.begin());
}

Result<ItemInstance*> place(Bag& bag, const ItemDefinition& d, std::uint32_t quantity,
                            ItemId id, StackPolicy policy, std::uint32_t slot) {
    if (!quantity || (policy == StackPolicy::separate && quantity > d.max_stack))
        return {E::invalid_argument};
    const auto extra = weight(quantity, d.unit_weight_g);
    if (extra > bag.max_weight_g - bag.weight_g) return {E::weight_limit};
    if (slot != UINT32_MAX && (slot >= bag.max_slots || find_slot(bag, slot) != bag.items.end()))
        return {E::slots_full};

    if (policy == StackPolicy::merge) {
        for (auto& row : bag.items) {
            if (row.definition_id != d.id) continue;
            const auto added = std::min(quantity, d.max_stack - row.quantity);
            row.quantity += added;
            quantity -= added;
            if (!quantity) {
                bag.weight_g += extra;
                return {E::none, &row};
            }
        }
    }

    const auto count = 1 + (quantity - 1) / d.max_stack;
    if (count > bag.max_slots - bag.items.size()) return {E::slots_full};
    if (count == 1) {
        if (slot == UINT32_MAX) slot = free_slot(bag);
        bag.items.push_back({id, d.id, quantity, slot});
    } else {
        const auto size = bag.items.size() + count;
        const auto occupied = occupied_slots(bag, size);
        bag.items.reserve(size);
        for (std::uint32_t i = 0; quantity; ++i) {
            if (occupied[i]) continue;
            const auto added = std::min(quantity, d.max_stack);
            bag.items.push_back({0, d.id, added, i});
            quantity -= added;
        }
    }
    bag.weight_g += extra;
    return {E::none, &bag.items.back()};
}

InventoryError take(Bag& bag, Iterator item, const ItemDefinition& d, std::uint32_t quantity) {
    if (!quantity) return E::invalid_argument;
    if (quantity > item->available_quantity()) return E::insufficient_quantity;
    bag.weight_g -= weight(quantity, d.unit_weight_g);
    item->quantity -= quantity;
    if (!item->quantity) bag.items.erase(item);
    return E::none;
}

InventoryError combine(Bag& source, Iterator from, Bag& target, Iterator to, const ItemDefinition& d) {
    if (from->definition_id != to->definition_id) return E::incompatible_items;
    if (!from->available_quantity()) return E::insufficient_quantity;
    const auto moved = std::min(from->available_quantity(), d.max_stack - to->quantity);
    if (!moved) return E::slots_full;
    const auto amount = weight(moved, d.unit_weight_g);
    if (&source != &target && amount > target.max_weight_g - target.weight_g) return E::weight_limit;
    to->quantity += moved;
    if (&source == &target) {
        from->quantity -= moved;
        if (!from->quantity) source.items.erase(from);
        return E::none;
    }
    target.weight_g += amount;
    return take(source, from, d, moved);
}
}
}
