#include "nautilus/systems/action/equipment_actions.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
bool EquipmentActions::request_switch(ActorRuntime& actor,uint64_t item) {
    if(!item||actor.mode==NAUTILUS_REST)return false;
    const auto gear=ctx_.inventory_system_.item_gear_for(actor.id,item);
    if(!gear)return false;
    const auto slot=static_cast<uint32_t>(ctx_.inventory_system_.gear_slot(gear-1));
    if(slot!=NAUTILUS_SLOT_MAIN_HAND&&slot!=NAUTILUS_SLOT_OFF_HAND)return false;
    actor.enable_weapon_control();
    actor.pending_item=item==ctx_.inventory_system_.worn_item_for(actor.id,slot)?0:item;
    if(actor.pending_item)abilities_.clear_attack_buffer(actor);
    start_switch(actor);return true;
}

CommandGate EquipmentActions::switch_gate(const ActorRuntime& actor) const {
    if(queries_.buffered_dodge(actor))return {};
    return actor.state.start_gate(NAUTILUS_QUICKSLOT_1,ctx_.config_.weapon_switch_s,ctx_.action_policies_.weapon_switch);
}

void EquipmentActions::start_switch(ActorRuntime& actor) {
    if(!actor.pending_item||switch_gate(actor).decide(queries_.actor_tags(actor))!=Admission::start)return;
    if(actor.start_action({NAUTILUS_QUICKSLOT_1,0,{},actor.id},ctx_.config_.weapon_switch_s,ctx_.action_policies_.weapon_switch,queries_.actor_tags(actor))){
        actor.combat->switch_gear_=ctx_.inventory_system_.item_gear_for(actor.id,actor.pending_item);
        abilities_.clear_attack_input(actor);abilities_.stop_sustained(actor);
    }
}

void EquipmentActions::update_switch(ActorRuntime& actor,double dt) {
    start_switch(actor);
    if(!queries_.switching(actor))return;
    auto& timeline=actor.state.equipment().timeline;
    const double previous=timeline.progress();timeline.advance(dt);
    if(previous<.5&&timeline.progress()>=.5&&actor.pending_item){
        const auto item=actor.pending_item;actor.pending_item=0;
        const auto gear=ctx_.inventory_system_.item_gear_for(actor.id,item);
        const auto slot=gear?static_cast<int32_t>(ctx_.inventory_system_.gear_slot(gear-1)):-1;
        const bool ok=slot>=0&&(item==ctx_.inventory_system_.worn_item_for(actor.id,static_cast<uint32_t>(slot))||
            ctx_.inventory_system_.equip_bag_item(actor.id,item,slot)==NAUTILUS_OK);
        if(actor.id==ctx_.actors_.player().id)ctx_.effects_.say(ctx_.effects_.user,ok?NAUTILUS_TOOL_EQUIPPED:NAUTILUS_TRADE_REJECTED);
    }
    if(timeline.complete()){timeline.finish();actor.combat->switch_gear_=0;}
}
}
