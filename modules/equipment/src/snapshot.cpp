#include "gamekit/equipment/equipment_manager.hpp"

namespace gamekit::equipment {
EquipmentState EquipmentManager::capture() const {
    EquipmentState state;
    state.slots.reserve(layout_.size());
    for (const auto& slot : layout_) state.slots.push_back(slot.name);
    state.owners = owners_;
    return state;
}

bool EquipmentManager::restore(EquipmentState state, EquipmentError* error) {
    using E = EquipmentError;
    const auto finish = [error](E code) {
        if (error) *error = code;
        return code == E::none;
    };
    if (!owners_.empty() || layout_.empty()) return finish(E::invalid_argument);
    if (state.slots.size() != layout_.size()) return finish(E::incompatible_slot);
    for (std::size_t i = 0; i < layout_.size(); ++i)
        if (state.slots[i] != layout_[i].name) return finish(E::incompatible_slot);

    // 唯一占用索引只从已校验的穿戴记录重建，不信任外部索引。
    std::unordered_set<ItemId> used;
    for (const auto& [owner, row] : state.owners) {
        if (!owner || row.size() != layout_.size()) return finish(E::invalid_argument);
        for (std::size_t i = 0; i < row.size(); ++i) {
            const auto& item = row[i];
            if (!item.item && item.item_definition_id.empty()) continue;
            const EquipmentDefinition* definition = nullptr;
            if (auto e = resolve(i, item, definition); e != E::none) return finish(e);
            if (!used.insert(item.item).second) return finish(E::invalid_item);
        }
    }
    owners_.swap(state.owners);
    used_.swap(used);
    return finish(E::none);
}
}
