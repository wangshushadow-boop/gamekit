#include "gamekit/inventory/inventory_manager.hpp"
#include "container_ops.hpp"

namespace gamekit::inventory {
using E = InventoryError;

InventoryState InventoryManager::capture() const {
    return {inventories_, reserved_, claimed_, next_inventory_id_, next_item_id()};
}

bool InventoryManager::restore(InventoryState state, InventoryError* error) {
    const auto finish = [error](InventoryError code) {
        if (error) *error = code;
        return code == E::none;
    };
    if (!inventories_.empty() || next_inventory_id_ != 1 || !state.next_item ||
        state.next_item > ItemIdSequence::limit + 1) return finish(E::invalid_argument);

    for (auto id : state.reserved)
        if (!state.containers.contains(id) || state.claimed.contains(id)) return finish(E::invalid_inventory);
    for (auto id : state.claimed)
        if (!state.containers.contains(id)) return finish(E::invalid_inventory);

    std::unordered_set<ItemId> seen;
    for (const auto& [id, bag] : state.containers) {
        if (!id || bag.id != id || !bag.max_slots || (state.next_container && id >= state.next_container))
            return finish(E::invalid_inventory);
        std::unordered_set<std::uint32_t> slots;
        std::uint64_t total = 0;
        for (const auto& item : bag.items) {
            const auto d = definitions_.find(item.definition_id);
            if (d == definitions_.end()) return finish(E::unknown_definition);
            if (!item.id || item.id >= state.next_item || !seen.insert(item.id).second ||
                item.slot_index >= bag.max_slots || !slots.insert(item.slot_index).second ||
                !item.quantity || item.quantity > d->second.max_stack) return finish(E::invalid_item);
            const auto amount = detail::weight(item.quantity, d->second.unit_weight_g);
            if (amount > bag.max_weight_g - total) return finish(E::weight_limit);
            total += amount;
        }
        if (total != bag.weight_g) return finish(E::invalid_argument);
    }

    // 各库存共用的序列由宿主在恢复前统一设置，单份快照不能回退它。
    if (ids_.use_count() == 1) {
        if (!ids_->initialize(state.next_item) && next_item_id() != state.next_item)
            return finish(E::invalid_argument);
    } else if (next_item_id() < state.next_item) {
        return finish(E::invalid_argument);
    }
    inventories_.swap(state.containers);
    reserved_.swap(state.reserved);
    claimed_.swap(state.claimed);
    next_inventory_id_ = state.next_container;
    return finish(E::none);
}

InventoryError InventoryManager::restore_at(InventoryId id, ItemId item, std::string_view definition,
                                             std::uint32_t quantity, std::uint32_t slot) {
    if (!item || item >= next_item_id() || contains_item(item)) return E::invalid_item;
    return insert_at(id, item, definition, quantity, slot);
}
}
