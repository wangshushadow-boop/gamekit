#include "nautilus/systems/action/action_context.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
CommandGate ActionContext::stamina_gate(CommandGate gate,const ActorRuntime& actor,double amount) const {
    gate.stamina=value(characters_.get_snapshot(actor.id)).stamina;
    gate.cost=amount;
    return gate;
}
bool ActionContext::has_stamina(const ActorRuntime& actor,double amount) const {
    return CommandGate::enough_stamina(value(characters_.get_snapshot(actor.id)).stamina,amount);
}
bool ActionContext::spend_stamina(ActorRuntime& actor,double amount) {
    if(!has_stamina(actor,amount))return false;
    if(amount>0){
        value(characters_.apply_stamina_delta(actor.id,-static_cast<float>(amount)));
        if(actor.combat)actor.combat->stamina_regen_delay_=config_.stamina_regen_delay_s;
    }
    return true;
}
}
