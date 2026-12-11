#include "nautilus/systems/player_assets_system.hpp"
#include <algorithm>

namespace nautilus {
nautilus_instance_quickbar PlayerAssetsSystem::instance_quickbar(const ActorRuntime& actor) const{
    nautilus_instance_quickbar state{};
    std::copy(actor.quickslots.begin(),actor.quickslots.end(),state.slots);
    state.held=inventory_system_.worn_item_for(actor.id,NAUTILUS_SLOT_MAIN_HAND);
    state.off_hand=inventory_system_.worn_item_for(actor.id,NAUTILUS_SLOT_OFF_HAND);
    state.pending=actor.pending_item;
    state.phase=action_system_.switch_phase(actor)>=0?actor.state.equipment().timeline.progress():-1.;
    return state;
}
nautilus_quickbar PlayerAssetsSystem::quickbar(const ActorRuntime& actor) const{
    // 旧只读投影仅用于已有诊断；真实快捷栏绑定的是实例。
    const auto instances=instance_quickbar(actor);
    nautilus_quickbar state{};
    // 利用按库存版本缓存的表现快照，避免每帧为四个快捷槽反复构造背包副本。
    const auto gear_of=[&](uint64_t id)->uint32_t{
        if(!id)return 0;
        const auto& rows=inventory_view_for(actor).items;
        const auto found=std::find_if(rows.begin(),rows.end(),[&](const auto& row){return row.id==id;});
        return found==rows.end()?0:static_cast<uint32_t>(inventory_system_.gear_index(found->definition_id)+1);
    };
    for(size_t i=0;i<actor.quickslots.size();++i)state.slots[i]=gear_of(instances.slots[i]);
    state.held=inventory_system_.worn_for(actor.id,0);
    state.pending=gear_of(instances.pending);
    state.phase=instances.phase;return state;
}
nautilus_error PlayerAssetsSystem::bind_quickslot(ActorRuntime& actor,uint32_t slot,uint32_t gear){
    if(slot>=actor.quickslots.size()||gear>inventory_system_.gear_count())return NAUTILUS_INVALID_ARGUMENT;
    const auto item=inventory_system_.first_owned_gear_for(actor.id,gear);
    if(gear&&!item)return NAUTILUS_DENIED;
    return bind_quickslot_item(actor,slot,item);
}
nautilus_error PlayerAssetsSystem::bind_quickslot_item(ActorRuntime& actor,uint32_t slot,uint64_t item){
    auto& slots=actor.quickslots;
    if(slot>=slots.size())return NAUTILUS_INVALID_ARGUMENT;
    if(item){
        const auto gear=inventory_system_.item_gear_for(actor.id,item);
        if(!gear)return NAUTILUS_DENIED;
        const auto target=inventory_system_.gear_slot(gear-1);
        if(target!=gamekit::equipment::Slot::main_hand&&target!=gamekit::equipment::Slot::off_hand)return NAUTILUS_DENIED;
    }
    if(slots[slot]==item)return NAUTILUS_OK;
    if(actor.pending_item==slots[slot])actor.pending_item=0;
    if(item)std::replace(slots.begin(),slots.end(),item,uint64_t{0});
    slots[slot]=item;
    return NAUTILUS_OK;
}

nautilus_error PlayerAssetsSystem::swap_quickslots(ActorRuntime& actor,uint32_t first,uint32_t second){
    if(first>=actor.quickslots.size()||second>=actor.quickslots.size())return NAUTILUS_INVALID_ARGUMENT;
    std::swap(actor.quickslots[first],actor.quickslots[second]);
    return NAUTILUS_OK;
}


}
