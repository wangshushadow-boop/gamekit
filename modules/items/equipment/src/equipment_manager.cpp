#include "gamekit/equipment/equipment_manager.hpp"
#include <algorithm>
#include <type_traits>
#include <utility>

namespace gamekit::equipment {
using E = EquipmentError;

namespace {
bool accepts(const Layout& layout, const EquipmentDefinition& d, const std::string& category) {
    const auto slot = std::ranges::find(layout, d.slot, &SlotRule::name);
    return slot != layout.end() && std::ranges::find(slot->categories, category) != slot->categories.end();
}
}

EquipmentError EquipmentManager::validate_config(const Layout& layout) const {
    if (!valid_layout(layout)) return E::invalid_argument;
    // 已绑定时，槽位索引还关联外部修正来源，禁止重新排序。
    if (!owners_.empty() &&
        !std::ranges::equal(layout, layout_, std::ranges::equal_to{}, &SlotRule::name, &SlotRule::name))
        return E::incompatible_slot;
    for (const auto& [id, entry] : definitions_)
        if (!accepts(layout, entry.definition, entry.category)) return E::incompatible_slot;
    return E::none;
}

EquipmentError EquipmentManager::apply_config(Layout layout) {
    if (auto e = validate_config(layout); e != E::none) return e;
    layout_ = std::move(layout);
    return E::none;
}

EquipmentError EquipmentManager::register_template(EquipmentDefinition d, std::string category) {
    if (!valid_definition(d)) return E::invalid_argument;
    if (definitions_.contains(d.item_definition_id) || std::ranges::any_of(definitions_, [&](const auto& row) {
            return row.second.definition.id == d.id;
        })) return E::duplicate_definition;
    if (!accepts(layout_, d, category)) return E::incompatible_slot;
    auto key = d.item_definition_id;
    definitions_.emplace(std::move(key), Registered{std::move(d), std::move(category)});
    return E::none;
}

Result<EquipmentDefinition> EquipmentManager::config(const std::string& item_definition_id) const {
    const auto it = definitions_.find(item_definition_id);
    if (it == definitions_.end()) return {E::unknown_definition};
    return {E::none, it->second.definition};
}

EquipmentError EquipmentManager::validate_config(const EquipmentDefinition& d, const Update& check) const {
    const auto it = definitions_.find(d.item_definition_id);
    if (!valid_definition(d) || it == definitions_.end()) return E::invalid_argument;
    const auto& current = it->second.definition;
    if (d.id != current.id || d.slot != current.slot) return E::invalid_argument;
    return check && !check(d) ? E::rejected : E::none;
}

EquipmentError EquipmentManager::apply_config(EquipmentDefinition d, const Update& update) {
    if (auto e = validate_config(d); e != E::none) return e;
    auto& current = definitions_.at(d.item_definition_id).definition;
    if (update && !update(d)) return E::rejected;
    static_assert(std::is_nothrow_move_assignable_v<EquipmentDefinition>);
    current = std::move(d);
    return E::none;
}

EquipmentError EquipmentManager::attach(OwnerId owner) {
    if (!owner || layout_.empty()) return E::invalid_argument;
    return owners_.try_emplace(owner, layout_.size()).second ? E::none : E::already_attached;
}

EquipmentError EquipmentManager::detach(OwnerId owner) {
    const auto it = owners_.find(owner);
    if (it == owners_.end()) return E::not_attached;
    for (const auto& slot : it->second)
        if (slot.item) return E::not_empty;
    owners_.erase(it);
    return E::none;
}

std::span<const Equipped> EquipmentManager::get_loadout(OwnerId owner) const noexcept {
    const auto it = owners_.find(owner);
    if (it == owners_.end()) return {};
    return it->second;
}

EquipmentError EquipmentManager::resolve(std::size_t slot, const Equipped& item,
                                         const EquipmentDefinition*& definition) const {
    if (!item.item || item.item_definition_id.empty()) return E::invalid_item;
    const auto it = definitions_.find(item.item_definition_id);
    if (it == definitions_.end()) return E::unknown_definition;
    definition = &it->second.definition;
    return definition->slot == layout_[slot].name ? E::none : E::incompatible_slot;
}

EquipmentError EquipmentManager::change(OwnerId owner, std::size_t slot, Operation operation,
                                        Equipped incoming, const Commit& commit) {
    const auto it = owners_.find(owner);
    if (it == owners_.end()) return E::not_attached;
    if (slot >= layout_.size()) return E::invalid_argument;
    auto& current = it->second[slot];
    switch (operation) {
    case Operation::equip:
        if (current.item) return E::slot_occupied;
        break;
    case Operation::swap:
        if (!current.item) return E::slot_empty;
        break;
    case Operation::unequip:
        if (!current.item) return E::slot_empty;
        if (incoming.item || !incoming.item_definition_id.empty()) return E::invalid_item;
        break;
    default:
        return E::invalid_argument;
    }

    // 先预留新实例，外部提交成功后只执行无分配的状态替换。
    const EquipmentDefinition* next = nullptr;
    if (operation != Operation::unequip) {
        if (auto e = resolve(slot, incoming, next); e != E::none) return e;
        if (!used_.insert(incoming.item).second) return E::invalid_item;
    }
    try {
        if (commit && !commit(current.item, next)) {
            used_.erase(incoming.item);
            return E::rejected;
        }
    } catch (...) {
        used_.erase(incoming.item);
        throw;
    }
    static_assert(std::is_nothrow_move_assignable_v<Equipped>);
    if (current.item) used_.erase(current.item);
    current = std::move(incoming);
    return E::none;
}
}
