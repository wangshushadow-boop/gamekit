#include "nautilus/ecs/systems/action/action_context.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/rules/combat_relations.hpp"
#include <cmath>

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
bool ActionActorFacts::can_spend_stamina(double amount) const noexcept {
    return alive && std::isfinite(stamina) && std::isfinite(amount) && amount >= 0 && stamina_budget().available >= amount;
}

bool ActionContext::spend_stamina(ActorRuntime& actor,double amount) {
    const auto facts = access_.facts(actor.id);
    if (!facts || !facts->can_spend_stamina(amount)) return false;
    return debit_stamina(actor,amount);
}

bool ActionContext::pay_ability_cost(ActorRuntime& actor,const gamekit::ability::ActivationPlan& plan){
    if(!plan)return false;
    const auto costs=plan.costs();
    if(costs.empty())return true;
    return costs.size()==1&&costs.front().resource=="stamina"&&debit_stamina(actor,costs.front().amount);
}

bool ActionContext::debit_stamina(ActorRuntime& actor,double amount){
    if(amount>0){
        if(!access_.change_stamina(actor.id,-static_cast<float>(amount)))return false;
        if(actor.combat)actor.combat->stamina_regen_delay_=config_.stamina_regen_delay_s;
    }
    return true;
}
}
