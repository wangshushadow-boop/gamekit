#include "nautilus/ecs/systems/action/equipment_actions.hpp"
#include <stdexcept>

namespace nautilus {
std::optional<uint32_t> EquipmentActions::switch_slot(const ActorRuntime& actor,uint64_t item)const {
    if(!item||actor.behavior.mode==NAUTILUS_REST)return {};
    const auto gear=ctx_.access_.item_gear(actor.id,item);
    if(!gear)return {};
    const auto slot=static_cast<uint32_t>(ctx_.access_.gear_slot(gear-1));
    if(slot!=NAUTILUS_SLOT_MAIN_HAND&&slot!=NAUTILUS_SLOT_OFF_HAND)return {};
    return slot;
}
bool EquipmentActions::request_switch(ActorRuntime& actor,uint64_t item) {
    const auto slot=switch_slot(actor,item);
    if(!slot)return false;
    actor.ensure_ability();
    actor.action.pending_item=item==ctx_.access_.worn_item(actor.id,*slot)?0:item;
    if(actor.action.pending_item)abilities_.clear_attack_buffer(actor);
    start_switch(actor);return true;
}

void EquipmentActions::start_switch(ActorRuntime& actor) {
    if(!actor.action.pending_item||queries_.buffered_dodge(actor))return;
    if(actor.start_action({NAUTILUS_QUICKSLOT_1,0,{},actor.id},ctx_.config_.weapon_switch_s,ctx_.action_policies_.weapon_switch,queries_.actor_tags(actor))){
        actor.combat->switch_gear_=ctx_.access_.item_gear(actor.id,actor.action.pending_item);
        abilities_.clear_attack_input(actor);abilities_.stop_sustained(actor);
    }
}

void EquipmentActions::update_switch(ActorRuntime& actor,double dt) {
    start_switch(actor);
    if(!queries_.switching(actor))return;
    const auto& timeline=actor.action.state.equipment();
    const auto before=timeline.capture();const double previous=timeline.progress();actor.action.state.advance(ActionGroup::equipment, dt);
    if(previous<.5&&timeline.progress()>=.5&&actor.action.pending_item){
        const auto item=actor.action.pending_item;
        const auto gear=ctx_.access_.item_gear(actor.id,item);
        const auto slot=gear?static_cast<int32_t>(ctx_.access_.gear_slot(gear-1)):-1;
        const auto result=slot<0?NAUTILUS_DENIED:item==ctx_.access_.worn_item(actor.id,static_cast<uint32_t>(slot))?
            NAUTILUS_OK:ctx_.access_.equip(actor.id,item,slot);
        // 预测没有资产提交权。未知结果在提交边界等待权威快照，不自行改变装备。
        if(result==NAUTILUS_NOT_READY){
            if(!actor.action.state.rewind(ActionGroup::equipment, before))throw std::logic_error("换装动作实例已改变");
            report_action(actor,{actor_switch_command,item,{},actor.id},ActionRequestStatus::awaiting_authority,NAUTILUS_ACTION_COMMIT);
            return;
        }
        report_action(actor,{actor_switch_command,item,{},actor.id},result==NAUTILUS_OK,NAUTILUS_ACTION_COMMIT);
        actor.action.pending_item=0;
        if(actor.player_controlled())ctx_.effects_.say(ctx_.effects_.user,result==NAUTILUS_OK?NAUTILUS_TOOL_EQUIPPED:NAUTILUS_TRADE_REJECTED);
    }
    if(timeline.complete()){actor.action.state.finish(ActionGroup::equipment);actor.combat->switch_gear_=0;}
}
}
