#include "gamekit/composition/loadouts.hpp"
#include <limits>
#include <utility>

namespace gamekit::composition {
namespace {
using E = EquipmentError;
using IE = inventory::InventoryError;
using CE = character::CharacterError;
using CoreError=equipment::EquipmentError;
E translate(CoreError e){return static_cast<E>(e);}
using Op = equipment::Operation;

character::ModifierUpdate modifiers_for(character::CharacterId id, inventory::InventoryId storage,
                                        std::size_t slot, const EquipmentDefinition* definition) {
    character::ModifierUpdate update;
    update.id = id;
    update.source_id = "equipment." + std::to_string(storage) + "." + std::to_string(slot);
    if (definition) {
        for (const auto& m : definition->modifiers) {
            const auto op = m.operation == equipment::ModifierOperation::add
                ? character::ModifierOperation::add : character::ModifierOperation::multiply;
            update.modifiers.push_back({update.source_id, m.attribute, op, m.value});
        }
    }
    return update;
}
E translate(IE error) {
    switch(error) {
        case IE::none: return E::none;
        case IE::slots_full: return E::slots_full;
        case IE::weight_limit: return E::weight_limit;
        case IE::invalid_inventory: return E::invalid_inventory;
        case IE::invalid_item: return E::invalid_item;
        default: return E::internal_error;
    }
}
}
EquipmentError Loadouts::validate_config(const equipment::Layout& layout) const {
    return translate(gear_.validate_config(layout));
}
EquipmentError Loadouts::apply_config(equipment::Layout layout) {
    return translate(gear_.apply_config(std::move(layout)));
}
EquipmentError Loadouts::register_template(EquipmentDefinition d){
    auto item=inventories_.config(d.item_definition_id);
    if(!item)return E::unknown_definition;
    if(item.value.max_stack!=1)return E::incompatible_slot;
    return translate(gear_.register_template(std::move(d),item.value.category));
}
// 配装规则与角色属性一起预检，任意穿戴者不兼容时整批拒绝。
bool Loadouts::update_modifiers(const EquipmentDefinition& next, bool validate_only) const {
    std::vector<character::ModifierUpdate> updates;
    for (const auto& [id, loadout] : loadouts_) {
        const auto row = gear_.get_loadout(id);
        for (std::size_t slot = 0; slot < row.size(); ++slot) {
            if (row[slot].item_definition_id != next.item_definition_id) continue;
            updates.push_back(modifiers_for(id, loadout.storage_id, slot, &next));
            break;
        }
    }
    return characters_.replace_modifiers_batch(updates, validate_only) == CE::none;
}
EquipmentError Loadouts::validate_config(const EquipmentDefinition& definition) const {
    return translate(gear_.validate_config(definition, [this](const auto& next) {
        return update_modifiers(next, true);
    }));
}
EquipmentError Loadouts::apply_config(EquipmentDefinition definition) {
    return translate(gear_.apply_config(std::move(definition), [this](const auto& next) {
        return update_modifiers(next, false);
    }));
}
EquipmentError Loadouts::attach(character::CharacterId id,inventory::InventoryId bag) {
    if(!gear_.slot_count())return E::invalid_argument;
    if(loadouts_.contains(id)) return E::already_attached;
    auto s=characters_.get_snapshot(id);
    if(!s || !s.value.alive) return E::invalid_character;
    if(inventories_.is_reserved(bag) || !inventories_.get_snapshot(bag)) return E::invalid_inventory;
    auto it=loadouts_.try_emplace(id,Binding{bag,0}).first;
    if(characters_.claim(id)!=CE::none){loadouts_.erase(it);return E::already_attached;}
    bool bag_claimed=false;
    auto cleanup=[&]{
        gear_.detach(id);
        if(bag_claimed)inventories_.release_claim(bag);
        characters_.release_claim(id);
        loadouts_.erase(it);
    };
    try {
        if(inventories_.claim(bag)!=IE::none){cleanup();return E::already_attached;}
        bag_claimed=true;
        if(gear_.attach(id)!=CoreError::none){cleanup();return E::internal_error;}
        auto r=inventories_.create_reserved(static_cast<std::uint32_t>(gear_.slot_count()),std::numeric_limits<std::uint64_t>::max());
        if(!r){cleanup();return translate(r.error);}
        it->second.storage_id=r.value;
    } catch (...) {cleanup();throw;}
    return E::none;
}
EquipmentError Loadouts::detach(character::CharacterId id) {
    auto it=loadouts_.find(id);
    if(it==loadouts_.end())return E::not_attached;
    auto detached=gear_.detach(id);
    if(detached!=CoreError::none)return translate(detached);
    if(inventories_.destroy_reserved(it->second.storage_id)!=IE::none)return E::internal_error;
    inventories_.release_claim(it->second.bag);
    characters_.release_claim(id);
    loadouts_.erase(it);
    return E::none;
}
Result<EquipmentLoadout> Loadouts::get_loadout(character::CharacterId id) const noexcept {
    const auto it = loadouts_.find(id);
    if (it == loadouts_.end()) return {E::not_attached};
    return {E::none, {id, it->second.bag, gear_.get_loadout(id)}};
}

EquipmentError Loadouts::equip(character::CharacterId id, std::uint32_t slot, inventory::ItemId item) {
    return change(id, slot, item, Op::equip);
}

EquipmentError Loadouts::swap(character::CharacterId id, std::uint32_t slot, inventory::ItemId item) {
    return change(id, slot, item, Op::swap);
}

EquipmentError Loadouts::unequip(character::CharacterId id, std::uint32_t slot) {
    return change(id, slot, 0, Op::unequip);
}

EquipmentError Loadouts::equip_from(character::CharacterId id, std::uint32_t slot, inventory::InventoryId bag,
                                    inventory::ItemId item) {
    if (!bag || !item || slot >= gear_.slot_count()) return E::invalid_argument;
    const auto row = gear_.get_loadout(id);
    if (row.empty()) return E::not_attached;
    return change(id, slot, item, row[slot].item ? Op::swap : Op::equip, bag);
}

EquipmentError Loadouts::unequip_to(character::CharacterId id, std::uint32_t slot,
                                    inventory::InventoryId bag, std::uint32_t target) {
    if (!bag) return E::invalid_inventory;
    return change(id, slot, 0, Op::unequip, bag, target);
}

EquipmentError Loadouts::change(character::CharacterId id, std::uint32_t slot, inventory::ItemId incoming,
                                Op operation, inventory::InventoryId bag_id, std::uint32_t target) {
    if (slot >= gear_.slot_count()) return E::invalid_argument;
    if (operation != Op::unequip && !incoming) return E::invalid_item;
    const auto it = loadouts_.find(id);
    if (it == loadouts_.end()) return E::not_attached;
    const auto& loadout = it->second;
    if (!bag_id) bag_id = loadout.bag;
    if (inventories_.is_reserved(bag_id)) return E::invalid_inventory;
    const auto state = characters_.get_snapshot(id);
    if (!state || (incoming && !state.value.alive)) return E::invalid_character;
    equipment::Equipped entry{incoming, {}};
    if (incoming) {
        const auto bag = inventories_.get_snapshot(bag_id);
        if (!bag) return E::invalid_inventory;
        const auto* item = bag.value.find_item(incoming);
        if (!item || item->quantity != 1) return E::invalid_item;
        entry.item_definition_id = item->definition_id;
    }

    // 装备先预留实例，库存准备交换，角色接受修正后再发布库存与槽位。
    E failure = E::none;
    const auto changed = gear_.change(id, slot, operation, std::move(entry),
        [&](inventory::ItemId outgoing, const EquipmentDefinition* next) {
            const auto update = modifiers_for(id, loadout.storage_id, slot, next);
            const auto error = inventories_.exchange_reserved(bag_id, loadout.storage_id, incoming, outgoing, [&] {
                if (characters_.replace_modifiers(id, update.source_id, update.modifiers) == CE::none) return true;
                failure = E::character_rejected;
                return false;
            }, target);
            if (failure == E::none) failure = translate(error);
            return failure == E::none;
        });
    return failure == E::none ? translate(changed) : failure;
}
}