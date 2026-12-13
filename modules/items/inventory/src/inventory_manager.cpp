#include "gamekit/inventory/inventory_manager.hpp"
#include "container_ops.hpp"

namespace gamekit::inventory {
using E = InventoryError;

InventoryError InventoryManager::register_template(ItemDefinition d) {
    if (!valid_definition(d)) return E::invalid_argument;
    if (!definitions_.try_emplace(d.id, std::move(d)).second) return E::duplicate_definition;
    return E::none;
}

InventoryError InventoryManager::replace_template(ItemDefinition d, bool validate_only) {
    auto it = definitions_.find(d.id);
    if (!valid_definition(d) || it == definitions_.end() || d.category != it->second.category)
        return E::invalid_argument;

    // 只重算受影响的容器，全部满足新限制后再发布定义和重量。
    std::vector<std::pair<InventorySnapshot*, std::uint64_t>> weights;
    for (auto& [id, bag] : inventories_) {
        auto total = bag.weight_g;
        for (const auto& item : bag.items) {
            if (item.definition_id != d.id) continue;
            if (item.quantity > d.max_stack) return E::incompatible_items;
            total -= detail::weight(item.quantity, it->second.unit_weight_g);
            const auto amount = detail::weight(item.quantity, d.unit_weight_g);
            if (amount > bag.max_weight_g - total) return E::weight_limit;
            total += amount;
        }
        if (total != bag.weight_g) weights.emplace_back(&bag, total);
    }
    if (!validate_only) {
        it->second = std::move(d);
        for (const auto& [bag, total] : weights) bag->weight_g = total;
    }
    return E::none;
}

Result<ItemDefinition> InventoryManager::get_definition(std::string_view id) const {
    auto it = definitions_.find(std::string(id));
    if (it == definitions_.end()) return {E::unknown_definition};
    return {E::none, it->second};
}

Result<InventoryId> InventoryManager::create(std::uint32_t max_slots, std::uint64_t max_weight_g) {
    if (!max_slots) return {E::invalid_argument};
    if (!next_inventory_id_) return {E::id_exhausted};
    auto id = next_inventory_id_;
    inventories_.emplace(id, InventorySnapshot{id, max_slots, max_weight_g, 0, {}});
    ++next_inventory_id_;
    return {E::none, id};
}

InventoryError InventoryManager::destroy_container(InventoryId id, bool reserved) {
    if (is_reserved(id) != reserved || claimed_.contains(id)) return E::invalid_argument;
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return E::invalid_inventory;
    if (!it->second.items.empty()) return E::not_empty;
    reserved_.erase(id);
    inventories_.erase(it);
    return E::none;
}

InventoryError InventoryManager::destroy(InventoryId id) {
    return destroy_container(id, false);
}

InventoryError InventoryManager::destroy_reserved(InventoryId id) {
    return destroy_container(id, true);
}

Result<InventorySnapshot> InventoryManager::get_snapshot(InventoryId id) const {
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return {E::invalid_inventory};
    return {E::none, it->second};
}

bool InventoryManager::contains_item(ItemId item) const noexcept {
    for (const auto& [id, bag] : inventories_)
        if (bag.find_item(item)) return true;
    return false;
}

InventoryError InventoryManager::claim(InventoryId id) {
    if (!inventories_.contains(id)) return E::invalid_inventory;
    if (is_reserved(id) || !claimed_.insert(id).second) return E::invalid_argument;
    return E::none;
}

void InventoryManager::release_claim(InventoryId id) noexcept { claimed_.erase(id); }

Result<InventoryId> InventoryManager::create_reserved(std::uint32_t slots, std::uint64_t max_weight_g) {
    auto r = create(slots, max_weight_g);
    if (!r) return r;
    try { reserved_.insert(r.value); }
    catch (...) { destroy(r.value); throw; }
    return r;
}
}
