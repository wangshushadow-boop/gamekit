#include "nautilus/nautilus_game.hpp"
#include <algorithm>

namespace nautilus {
nautilus_quickbar Game::quickbar() const{
    nautilus_quickbar state{};
    std::copy(quickslots_.begin(),quickslots_.end(),state.slots);
    state.held=inventory_system_.worn(NAUTILUS_SLOT_MAIN_HAND);
    state.pending=desired_gear_;
    state.phase=switching()?player_actor().state.equipment().timeline.progress():-1.;
    return state;
}

nautilus_error Game::bind_quickslot(uint32_t slot,uint32_t gear){
    if(slot>=quickslots_.size()||gear>InventorySystem::gear_names.size())return NAUTILUS_INVALID_ARGUMENT;
    if(gear&&(inventory_system_.gear_slot(gear-1)!=gamekit::equipment::Slot::main_hand||
       !(owned_gear_mask()&(1u<<(gear-1)))))return NAUTILUS_DENIED;
    // 一个装备定义在当前玩家库存中唯一；跨背包和读档均按定义保持绑定。
    if(quickslots_[slot]==gear)return NAUTILUS_OK;
    if(desired_gear_==quickslots_[slot])desired_gear_=0;
    if(gear)std::replace(quickslots_.begin(),quickslots_.end(),gear,0u);
    quickslots_[slot]=gear;
    return NAUTILUS_OK;
}

nautilus_error Game::swap_quickslots(uint32_t first,uint32_t second){
    if(first>=quickslots_.size()||second>=quickslots_.size())return NAUTILUS_INVALID_ARGUMENT;
    std::swap(quickslots_[first],quickslots_[second]);
    return NAUTILUS_OK;
}

void Game::select_quickslot(uint32_t index){
    const auto gear=quickslots_[index];
    if(!gear)return;
    desired_gear_=gear==inventory_system_.worn(0)?0:gear;
    if(desired_gear_)action_system_.clear_attack_buffer();
    // 同一固定步先选槽再按攻击时，由先到的换装先占用动作组。
    start_weapon_switch_if_ready();
}

void Game::start_weapon_switch_if_ready(){
    if(!desired_gear_||action_system_.buffered_dodge())return;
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
    if(previous<.5&&timeline.progress()>=.5&&desired_gear_){
        const auto gear=desired_gear_;
        desired_gear_=0;
        if(!equip_definition(gear-1)){
            if(!(owned_gear_mask()&(1u<<(gear-1))))std::replace(quickslots_.begin(),quickslots_.end(),gear,0u);
            say(NAUTILUS_TRADE_REJECTED);
        }
    }
    if(timeline.complete())timeline.finish();
}
}
