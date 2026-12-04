#include "nautilus/systems/player_assets_system.hpp"
#include <algorithm>

namespace nautilus {
nautilus_instance_quickbar PlayerAssetsSystem::instance_quickbar() const{
    nautilus_instance_quickbar state{};
    std::copy(quickslots_.begin(),quickslots_.end(),state.slots);
    state.held=inventory_system_.worn_item(NAUTILUS_SLOT_MAIN_HAND);
    state.off_hand=inventory_system_.worn_item(NAUTILUS_SLOT_OFF_HAND);
    state.pending=player_actor().pending_item;
    state.phase=switching()?player_actor().state.equipment().timeline.progress():-1.;
    return state;
}
nautilus_quickbar PlayerAssetsSystem::quickbar() const{
    // 旧只读投影仅用于已有诊断；真实快捷栏绑定的是实例。
    const auto instances=instance_quickbar();
    nautilus_quickbar state{};
    // 利用按库存版本缓存的表现快照，避免每帧为四个快捷槽反复构造背包副本。
    const auto gear_of=[&](uint64_t id)->uint32_t{
        if(!id)return 0;
        const auto& rows=player_inventory_view().items;
        const auto found=std::find_if(rows.begin(),rows.end(),[&](const auto& row){return row.id==id;});
        return found==rows.end()?0:static_cast<uint32_t>(inventory_system_.gear_index(found->definition_id)+1);
    };
    for(size_t i=0;i<quickslots_.size();++i)state.slots[i]=gear_of(instances.slots[i]);
    state.held=inventory_system_.worn(0);
    state.pending=gear_of(instances.pending);
    state.phase=instances.phase;return state;
}
nautilus_error PlayerAssetsSystem::bind_quickslot(uint32_t slot,uint32_t gear){
    if(slot>=quickslots_.size()||gear>inventory_system_.gear_count())return NAUTILUS_INVALID_ARGUMENT;
    const auto item=inventory_system_.first_owned_gear(gear);
    if(gear&&!item)return NAUTILUS_DENIED;
    return bind_quickslot_item(slot,item);
}
nautilus_error PlayerAssetsSystem::bind_quickslot_item(uint32_t slot,uint64_t item){
    if(slot>=quickslots_.size())return NAUTILUS_INVALID_ARGUMENT;
    if(item){
        const auto gear=inventory_system_.player_item_gear(item);
        if(!gear)return NAUTILUS_DENIED;
        const auto target=inventory_system_.gear_slot(gear-1);
        if(target!=gamekit::equipment::Slot::main_hand&&target!=gamekit::equipment::Slot::off_hand)return NAUTILUS_DENIED;
    }
    if(quickslots_[slot]==item)return NAUTILUS_OK;
    if(player_actor().pending_item==quickslots_[slot])player_actor().pending_item=0;
    if(item)std::replace(quickslots_.begin(),quickslots_.end(),item,uint64_t{0});
    quickslots_[slot]=item;
    return NAUTILUS_OK;
}

nautilus_error PlayerAssetsSystem::swap_quickslots(uint32_t first,uint32_t second){
    if(first>=quickslots_.size()||second>=quickslots_.size())return NAUTILUS_INVALID_ARGUMENT;
    std::swap(quickslots_[first],quickslots_[second]);
    return NAUTILUS_OK;
}

void PlayerAssetsSystem::select_quickslot(uint32_t index){
    if(index>=quickslots_.size())return;
    const auto item=quickslots_[index];if(!item)return;
    if(!action_system_.request_switch(player_actor(),item)&&!inventory_system_.player_item_gear(item))quickslots_[index]=0;
}
}
