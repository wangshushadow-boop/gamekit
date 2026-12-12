#include "gamekit/composition/loadouts.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace gamekit::composition {
namespace {
using E = EquipmentError;
using IE = inventory::InventoryError;
using CE = character::CharacterError;
using CoreError=equipment::EquipmentError;
E translate(CoreError e){return static_cast<E>(e);}
character::ModifierOperation convert(equipment::ModifierOperation op){
    return op==equipment::ModifierOperation::add?character::ModifierOperation::add:character::ModifierOperation::multiply;
}
constexpr std::array<std::string_view,slot_count> names{"main_hand","off_hand","head","chest","legs","feet","ring"};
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
Slot Loadouts::slot(std::string_view name){
    return static_cast<Slot>(std::find(names.begin(),names.end(),name)-names.begin());
}
void Loadouts::configure_default(){
    configure({{"main_hand",{"weapon","tool"}},{"off_hand",{"weapon","armor"}},
        {"head",{"armor"}},{"chest",{"armor"}},{"legs",{"armor"}},{"feet",{"armor"}},{"ring",{"accessory"}}});
}
bool Loadouts::configure(equipment::Layout layout,bool validate_only){
    if(layout.size()!=names.size())return false;
    for(size_t i=0;i<names.size();++i)if(layout[i].name!=names[i])return false;
    if(validate_only){auto copy=gear_;return copy.configure(std::move(layout))==CoreError::none;}
    return gear_.configure(std::move(layout))==CoreError::none;
}
EquipmentError Loadouts::register_template(EquipmentDefinition d){
    auto item=inventories_.get_definition(d.item_definition_id);
    if(!item)return E::unknown_definition;
    if(item.value.max_stack!=1)return E::incompatible_slot;
    return translate(gear_.register_template(std::move(d),item.value.category));
}
EquipmentError Loadouts::replace_template(EquipmentDefinition d,bool validate_only){
    const auto index=static_cast<size_t>(slot(d.slot));
    return translate(gear_.replace_template(d,validate_only,[&]{
        std::vector<character::CharacterManager::ModifierUpdate> updates;
        for(const auto& [id,loadout]:loadouts_){
            if(gear_.get_loadout(id)->at(index).definition!=d.item_definition_id)continue;
            auto& update=updates.emplace_back();
            update.id=id;update.source="equipment."+std::to_string(loadout.storage_id)+"."+std::to_string(index);
            for(const auto& m:d.modifiers)update.modifiers.push_back({update.source,m.attribute,convert(m.operation),m.value});
        }
        return characters_.replace_modifiers_batch(updates,validate_only)==CE::none;
    }));
}
EquipmentError Loadouts::attach(character::CharacterId id,inventory::InventoryId bag) {
    if(loadouts_.contains(id)) return E::already_attached;
    auto s=characters_.get_snapshot(id);
    if(!s || !s.value.alive) return E::invalid_character;
    if(inventories_.is_reserved(bag) || !inventories_.get_snapshot(bag)) return E::invalid_inventory;
    auto [it,inserted]=loadouts_.try_emplace(id,Loadout{bag,0});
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
        auto r=inventories_.create_reserved(static_cast<std::uint32_t>(slot_count),std::numeric_limits<std::uint64_t>::max());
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
Result<EquipmentLoadout> Loadouts::get_loadout(character::CharacterId id) const {
    auto it=loadouts_.find(id);
    if(it==loadouts_.end())return {E::not_attached};
    EquipmentLoadout result{id,it->second.bag,{}};
    const auto& row=*gear_.get_loadout(id);
    for(size_t index=0;index<row.size();++index)result.items[index]=row[index].item;
    return {E::none,result};
}
EquipmentError Loadouts::equip(character::CharacterId id,Slot slot,inventory::ItemId item) {
    if(!item)return E::invalid_item;
    return change(id,slot,item,false);
}
EquipmentError Loadouts::swap(character::CharacterId id,Slot slot,inventory::ItemId item) {
    if(!item)return E::invalid_item;
    return change(id,slot,item,true);
}
EquipmentError Loadouts::unequip(character::CharacterId id,Slot slot) {
    return change(id,slot,0,true);
}
EquipmentError Loadouts::equip_from(character::CharacterId id,Slot slot,inventory::InventoryId bag,inventory::ItemId item){
    if(!item||!bag||static_cast<size_t>(slot)>=slot_count)return E::invalid_argument;
    const auto state=get_loadout(id);if(!state)return state.error;
    return change(id,slot,item,state.value.items[static_cast<size_t>(slot)]!=0,bag);
}
EquipmentError Loadouts::unequip_to(character::CharacterId id,Slot slot,inventory::InventoryId bag,std::uint32_t target){
    if(!bag)return E::invalid_inventory;
    return change(id,slot,0,true,bag,target);
}
EquipmentError Loadouts::change(character::CharacterId id,Slot slot,inventory::ItemId incoming,bool occupied,inventory::InventoryId bag_id,std::uint32_t target) {
    const auto index=static_cast<std::size_t>(slot);
    if(index>=slot_count)return E::invalid_argument;
    auto it=loadouts_.find(id);
    if(it==loadouts_.end())return E::not_attached;
    auto& loadout=it->second;
    if(!bag_id)bag_id=loadout.bag;
    if(inventories_.is_reserved(bag_id))return E::invalid_inventory;
    const auto outgoing=gear_.get_loadout(id)->at(index).item;
    if(occupied && !outgoing)return E::slot_empty;
    if(!occupied && outgoing)return E::slot_occupied;
    auto s=characters_.get_snapshot(id);
    if(!s || (incoming && !s.value.alive))return E::invalid_character;
    // 来源固定为每个角色保留容器的槽位；换装一次替换，不重复叠加。
    const auto source="equipment."+std::to_string(loadout.storage_id)+"."+std::to_string(index);
    equipment::Equipped entry{incoming,{}};
    if(incoming) {
        auto bag=inventories_.get_snapshot(bag_id);
        if(!bag)return E::invalid_inventory;
        auto item=std::find_if(bag.value.items.begin(),bag.value.items.end(),[&](const auto& x){return x.id==incoming;});
        if(item==bag.value.items.end() || item->quantity!=1)return E::invalid_item;
        entry.definition=item->definition_id;
    }
    E failure=E::none;
    auto changed=gear_.change(id,index,std::move(entry),occupied,[&](const EquipmentDefinition* d){
        std::vector<character::Modifier> modifiers;
        if(d)for(const auto& m:d->modifiers)modifiers.push_back({source,m.attribute,convert(m.operation),m.value});
        auto error=inventories_.exchange_items(bag_id,loadout.storage_id,incoming,outgoing,[&]{
            if(characters_.replace_modifiers(id,source,modifiers)==CE::none)return true;
            failure=E::character_rejected;
            return false;
        },target);
        if(failure==E::none)failure=translate(error);
        return failure==E::none;
    });
    return failure==E::none?translate(changed):failure;
}
}
