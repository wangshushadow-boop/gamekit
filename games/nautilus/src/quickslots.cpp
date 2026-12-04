#include "nautilus/nautilus_game.hpp"
#include <algorithm>

namespace nautilus {
nautilus_instance_quickbar Game::instance_quickbar() const{
    nautilus_instance_quickbar state{};
    std::copy(quickslots_.begin(),quickslots_.end(),state.slots);
    state.held=inventory_system_.worn_item(NAUTILUS_SLOT_MAIN_HAND);
    state.pending=desired_item_;
    state.phase=switching()?player_actor().state.equipment().timeline.progress():-1.;
    return state;
}
nautilus_quickbar Game::quickbar() const{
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
nautilus_error Game::bind_quickslot(uint32_t slot,uint32_t gear){
    if(slot>=quickslots_.size()||gear>inventory_system_.gear_count())return NAUTILUS_INVALID_ARGUMENT;
    const auto item=inventory_system_.first_owned_gear(gear);
    if(gear&&!item)return NAUTILUS_DENIED;
    return bind_quickslot_item(slot,item);
}
nautilus_error Game::bind_quickslot_item(uint32_t slot,uint64_t item){
    if(slot>=quickslots_.size())return NAUTILUS_INVALID_ARGUMENT;
    if(item){
        const auto gear=inventory_system_.player_item_gear(item);
        if(!gear||inventory_system_.gear_slot(gear-1)!=gamekit::equipment::Slot::main_hand)return NAUTILUS_DENIED;
    }
    if(quickslots_[slot]==item)return NAUTILUS_OK;
    if(desired_item_==quickslots_[slot])desired_item_=0;
    if(item)std::replace(quickslots_.begin(),quickslots_.end(),item,uint64_t{0});
    quickslots_[slot]=item;
    return NAUTILUS_OK;
}

nautilus_error Game::swap_quickslots(uint32_t first,uint32_t second){
    if(first>=quickslots_.size()||second>=quickslots_.size())return NAUTILUS_INVALID_ARGUMENT;
    std::swap(quickslots_[first],quickslots_[second]);
    return NAUTILUS_OK;
}

void Game::select_quickslot(uint32_t index){
    const auto item=quickslots_[index];
    if(!item)return;
    desired_item_=item==inventory_system_.worn_item(0)?0:item;
    if(desired_item_)action_system_.clear_attack_buffer();
    // 同一固定步先选槽再按攻击时，由先到的换装先占用动作组。
    start_weapon_switch_if_ready();
}

void Game::start_weapon_switch_if_ready(){
    if(!desired_item_||action_system_.buffered_dodge())return;
    if(player_actor().start_action({switch_action,0,{},player_actor().id},config_.weapon_switch_s,action_system_.policies().weapon_switch,action_system_.action_tags()))
        action_system_.clear_attack_input();
}

void Game::update_weapon_switch(double dt){
    start_weapon_switch_if_ready();
    if(!switching())return;
    auto& timeline=player_actor().state.equipment().timeline;
    // 前半段仍握旧武器。中点取最后的选择，事务成功后模型、属性和 HUD 一起更新。
    const double previous=timeline.progress();
    timeline.advance(dt);
    if(previous<.5&&timeline.progress()>=.5&&desired_item_){
        const auto item=desired_item_;
        desired_item_=0;
        if(item!=inventory_system_.worn_item(0)&&equip_bag_item(item,NAUTILUS_SLOT_MAIN_HAND)!=NAUTILUS_OK){
            if(!inventory_system_.player_item_gear(item))std::replace(quickslots_.begin(),quickslots_.end(),item,uint64_t{0});
            say(NAUTILUS_TRADE_REJECTED);
        }
    }
    if(timeline.complete())timeline.finish();
}
}
