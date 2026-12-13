#include "gamekit/inventory/inventory_manager.hpp"
#include "container_ops.hpp"

namespace gamekit::inventory {
using E = InventoryError;

InventoryState InventoryManager::capture() const {
    return {inventories_, reserved_, claimed_, next_inventory_id_, next_item_id(), reservations_};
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
    std::unordered_map<ItemId, std::uint32_t> locked;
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
                !item.quantity || item.quantity > d->second.max_stack ||
                item.locked_quantity > item.quantity) return finish(E::invalid_item);
            if (item.locked_quantity) locked.emplace(item.id, item.locked_quantity);
            const auto amount = detail::weight(item.quantity, d->second.unit_weight_g);
            if (amount > bag.max_weight_g - total) return finish(E::weight_limit);
            total += amount;
        }
        if (total != bag.weight_g) return finish(E::invalid_argument);
    }

    // 逐份扣除快照声明的锁，校验同一堆上多笔分配的总量，不做可能溢出的累加。
    for (const auto& [id, record] : state.reservations) {
        if (!id || !record.source || (state.next_container && record.source >= state.next_container) ||
            state.reserved.contains(record.source) || !record.quantity || record.remaining > record.quantity)
            return finish(E::invalid_argument);
        if (!definitions_.contains(record.definition_id)) return finish(E::unknown_definition);
        // 已结束的记录仅用于防止编号复用，原容器可以已经销毁。
        if (!record.remaining) {
            if (!record.allocations.empty()) return finish(E::invalid_argument);
            continue;
        }
        const auto source = state.containers.find(record.source);
        if (source == state.containers.end()) return finish(E::invalid_inventory);
        auto remaining = record.remaining;
        std::unordered_set<ItemId> allocated;
        for (const auto& part : record.allocations) {
            if (!part.quantity || part.quantity > remaining || !allocated.insert(part.item).second)
                return finish(E::invalid_argument);
            const auto* item = source->second.find_item(part.item);
            auto total = locked.find(part.item);
            if (!item || item->definition_id != record.definition_id ||
                total == locked.end() || part.quantity > total->second) return finish(E::invalid_item);
            remaining -= part.quantity;
            total->second -= part.quantity;
            if (!total->second) locked.erase(total);
        }
        if (remaining) return finish(E::invalid_argument);
    }
    if (!locked.empty()) return finish(E::invalid_item);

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
    reservations_.swap(state.reservations);
    next_inventory_id_ = state.next_container;
    return finish(E::none);
}

InventoryError InventoryManager::restore_at(InventoryId id, ItemId item, std::string_view definition,
                                             std::uint32_t quantity, std::uint32_t slot) {
    if (!item || item >= next_item_id() || contains_item(item)) return E::invalid_item;
    return insert_at(id, item, definition, quantity, slot);
}
}
