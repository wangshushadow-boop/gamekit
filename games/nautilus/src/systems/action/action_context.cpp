#include "nautilus/systems/action/action_context.hpp"
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
ActionAccess ActionAccess::authority(gamekit::character::CharacterManager& characters,InventorySystem& inventory){
    return {
        [&characters](ActorId id)->std::optional<ActionActorFacts>{
            const auto snapshot=characters.get_snapshot(id);
            if(!snapshot)return std::nullopt;
            const auto& v=snapshot.value;
            return ActionActorFacts{v.alive,v.resources.at("stamina"),v.effective_attributes.at("max_stamina"),
                                    v.effective_attributes.at("movement_speed_mps"),v.faction};
        },
        [&characters](ActorId id,float delta){return bool(characters.apply_resource_delta(id,"stamina",delta));},
        [&inventory](ActorId id,uint32_t slot){return inventory.worn_for(id,slot);},
        [&inventory](ActorId id,uint32_t slot){return inventory.worn_item_for(id,slot);},
        [&inventory](ActorId id,uint64_t item){return inventory.item_gear_for(id,item);},
        [&inventory](uint32_t gear){return inventory.gear_slot(gear);},
        [&inventory](ActorId id,uint64_t item,int32_t slot){return inventory.equip_bag_item(id,item,slot);},
        [&characters](ActorId source,ActorId target){
            const auto a=characters.get_snapshot(source),b=characters.get_snapshot(target);
            return a&&b&&a.value.alive&&b.value.alive&&hostile(a.value.faction,b.value.faction);
        }
    };
}
CommandGate ActionContext::stamina_gate(CommandGate gate,const ActorRuntime& actor,double amount) const {
    const auto facts=access_.facts(actor.id);
    gate.stamina=facts?facts->stamina:0.;
    gate.cost=amount;
    return gate;
}
bool ActionContext::has_stamina(const ActorRuntime& actor,double amount) const {
    const auto facts=access_.facts(actor.id);
    return facts&&facts->alive&&CommandGate::enough_stamina(facts->stamina,amount);
}
bool ActionContext::spend_stamina(ActorRuntime& actor,double amount) {
    if(!has_stamina(actor,amount))return false;
    if(amount>0){
        if(!access_.change_stamina(actor.id,-static_cast<float>(amount)))return false;
        if(actor.combat)actor.combat->stamina_regen_delay_=config_.stamina_regen_delay_s;
    }
    return true;
}
}
