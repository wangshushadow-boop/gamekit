#include "gamekit/equipment/equipment_manager.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace gamekit::equipment {
namespace {
using E = EquipmentError;
using IE = inventory::InventoryError;
using CE = character::CharacterError;
bool identifier(std::string_view id) {
    return !id.empty() && id.size()<=63 && std::all_of(id.begin(),id.end(),[](char c){
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-';
    });
}
bool compatible(Slot slot,const std::string& category) {
    switch(slot) {
        case Slot::main_hand: return category=="weapon" || category=="tool";
        case Slot::off_hand: return category=="weapon" || category=="armor";
        case Slot::head: case Slot::chest: case Slot::legs: case Slot::feet: return category=="armor";
        case Slot::ring: return category=="accessory";
        default: return false;
    }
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
bool valid_definition(const EquipmentDefinition& d) {
    if(d.schema_version!=1 || !identifier(d.id) || !identifier(d.item_definition_id) ||
       static_cast<std::size_t>(d.slot)>=slot_count) return false;
    std::set<std::pair<character::Attribute,character::ModifierOperation>> keys;
    for(const auto& m:d.modifiers) {
        if(static_cast<unsigned>(m.attribute)>static_cast<unsigned>(character::Attribute::movement_speed_mps) ||
           (m.operation!=character::ModifierOperation::add && m.operation!=character::ModifierOperation::multiply) ||
           !std::isfinite(m.value) || (m.operation==character::ModifierOperation::multiply && m.value<0) ||
           !keys.emplace(m.attribute,m.operation).second) return false;
    }
    return true;
}
EquipmentError EquipmentManager::register_template(EquipmentDefinition d) {
    if(!valid_definition(d)) return E::invalid_argument;
    if(definitions_.contains(d.item_definition_id) ||
       std::any_of(definitions_.begin(),definitions_.end(),[&](const auto& x){return x.second.id==d.id;}))
        return E::duplicate_definition;
    auto item=inventories_.get_definition(d.item_definition_id);
    if(!item) return E::unknown_definition;
    if(item.value.max_stack!=1 || !compatible(d.slot,item.value.category)) return E::incompatible_slot;
    auto key=d.item_definition_id;
    definitions_.emplace(std::move(key),std::move(d));
    return E::none;
}
EquipmentError EquipmentManager::replace_template(EquipmentDefinition d,bool validate_only){
    auto it=definitions_.find(d.item_definition_id);
    if(!valid_definition(d)||it==definitions_.end()||d.id!=it->second.id||d.slot!=it->second.slot)return E::invalid_argument;
    std::vector<character::CharacterManager::ModifierUpdate> updates;
    const auto index=static_cast<size_t>(d.slot);
    for(const auto& [id,loadout]:loadouts_){
        if(!loadout.state.items[index])continue;
        const auto storage=inventories_.get_snapshot(loadout.storage_id);
        if(!storage)return E::invalid_inventory;
        for(const auto& item:storage.value.items)if(item.id==loadout.state.items[index]&&item.definition_id==d.item_definition_id){
            auto& update=updates.emplace_back();
            update.id=id;update.source="equipment."+std::to_string(loadout.storage_id)+"."+std::to_string(index);
            for(const auto& m:d.modifiers)update.modifiers.push_back({update.source,m.attribute,m.operation,m.value});
        }
    }
    if(characters_.replace_modifiers_batch(updates,validate_only)!=CE::none)return E::character_rejected;
    if(!validate_only)it->second=std::move(d);
    return E::none;
}
EquipmentError EquipmentManager::attach(character::CharacterId id,inventory::InventoryId bag) {
    if(loadouts_.contains(id)) return E::already_attached;
    auto s=characters_.get_snapshot(id);
    if(!s || !s.value.alive) return E::invalid_character;
    if(inventories_.is_reserved(bag) || !inventories_.get_snapshot(bag)) return E::invalid_inventory;
    auto [it,inserted]=loadouts_.try_emplace(id,Loadout{EquipmentLoadout{id,bag,{}},0});
    if(characters_.claim(id)!=CE::none){loadouts_.erase(it);return E::already_attached;}
    bool bag_claimed=false;
    auto cleanup=[&]{
        if(bag_claimed)inventories_.release_claim(bag);
        characters_.release_claim(id);
        loadouts_.erase(it);
    };
    try {
        if(inventories_.claim(bag)!=IE::none){cleanup();return E::already_attached;}
        bag_claimed=true;
        auto r=inventories_.create_reserved(static_cast<std::uint32_t>(slot_count),std::numeric_limits<std::uint64_t>::max());
        if(!r){cleanup();return translate(r.error);}
        it->second.storage_id=r.value;
    } catch (...) {cleanup();throw;}
    return E::none;
}
EquipmentError EquipmentManager::detach(character::CharacterId id) {
    auto it=loadouts_.find(id);
    if(it==loadouts_.end())return E::not_attached;
    if(std::any_of(it->second.state.items.begin(),it->second.state.items.end(),[](auto item){return item!=0;}))
        return E::not_empty;
    if(inventories_.destroy_reserved(it->second.storage_id)!=IE::none)return E::internal_error;
    inventories_.release_claim(it->second.state.inventory_id);
    characters_.release_claim(id);
    loadouts_.erase(it);
    return E::none;
}
Result<EquipmentLoadout> EquipmentManager::get_loadout(character::CharacterId id) const {
    auto it=loadouts_.find(id);
    if(it==loadouts_.end())return {E::not_attached};
    return {E::none,it->second.state};
}
EquipmentError EquipmentManager::equip(character::CharacterId id,Slot slot,inventory::ItemId item) {
    if(!item)return E::invalid_item;
    return change(id,slot,item,false);
}
EquipmentError EquipmentManager::swap(character::CharacterId id,Slot slot,inventory::ItemId item) {
    if(!item)return E::invalid_item;
    return change(id,slot,item,true);
}
EquipmentError EquipmentManager::unequip(character::CharacterId id,Slot slot) {
    return change(id,slot,0,true);
}
EquipmentError EquipmentManager::equip_from(character::CharacterId id,Slot slot,inventory::InventoryId bag,inventory::ItemId item){
    if(!item||!bag||static_cast<size_t>(slot)>=slot_count)return E::invalid_argument;
    const auto state=get_loadout(id);if(!state)return state.error;
    return change(id,slot,item,state.value.items[static_cast<size_t>(slot)]!=0,bag);
}
EquipmentError EquipmentManager::unequip_to(character::CharacterId id,Slot slot,inventory::InventoryId bag,std::uint32_t target){
    if(!bag)return E::invalid_inventory;
    return change(id,slot,0,true,bag,target);
}
EquipmentError EquipmentManager::change(character::CharacterId id,Slot slot,inventory::ItemId incoming,bool occupied,inventory::InventoryId bag_id,std::uint32_t target) {
    const auto index=static_cast<std::size_t>(slot);
    if(index>=slot_count)return E::invalid_argument;
    auto it=loadouts_.find(id);
    if(it==loadouts_.end())return E::not_attached;
    auto& loadout=it->second;
    if(!bag_id)bag_id=loadout.state.inventory_id;
    if(inventories_.is_reserved(bag_id))return E::invalid_inventory;
    const auto outgoing=loadout.state.items[index];
    if(occupied && !outgoing)return E::slot_empty;
    if(!occupied && outgoing)return E::slot_occupied;
    auto s=characters_.get_snapshot(id);
    if(!s || (incoming && !s.value.alive))return E::invalid_character;
    // 来源固定为每个角色保留容器的槽位；换装一次替换，不重复叠加。
    const auto source="equipment."+std::to_string(loadout.storage_id)+"."+std::to_string(index);
    std::vector<character::Modifier> modifiers;
    if(incoming) {
        auto bag=inventories_.get_snapshot(bag_id);
        if(!bag)return E::invalid_inventory;
        auto item=std::find_if(bag.value.items.begin(),bag.value.items.end(),[&](const auto& x){return x.id==incoming;});
        if(item==bag.value.items.end() || item->quantity!=1)return E::invalid_item;
        auto d=definitions_.find(item->definition_id);
        if(d==definitions_.end())return E::unknown_definition;
        if(d->second.slot!=slot)return E::incompatible_slot;
        for(const auto& m:d->second.modifiers)modifiers.push_back({source,m.attribute,m.operation,m.value});
    }
    auto result=CE::none;
    // 背包先准备双向交换，属性替换成功后仅提交无异常的容器移动。
    auto error=inventories_.exchange_items(bag_id,loadout.storage_id,incoming,outgoing,[&]{
        result=characters_.replace_modifiers(id,source,modifiers);
        return result==CE::none;
    },target);
    if(result!=CE::none)return E::character_rejected;
    if(error!=IE::none)return translate(error);
    loadout.state.items[index]=incoming;
    return E::none;
}
}
