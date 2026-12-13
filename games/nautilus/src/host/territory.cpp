#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
namespace property=business::community::property;
namespace payments=business::civilization::payments;
CharacterDomain* GameHost::writable_character(const Binding& who){
    if(!current(who)||instance_busy(who.address.instance_id))return nullptr;
    return &runtime(who.address.instance_id).domain_;
}
bool WorldServices::has_planet_assets(uint64_t id)const{
    return warfare_.references_planet(id)||world_events_.references_planet(id)||law_enforcement_.references_planet(id)||
        !terraforming_.regions(id).empty()||exploration_.references_planet(id)||diplomacy_.references_planet(id)||
        !construction_.buildings(id).empty()||population_.view(id)||supply_networks_.revision(id);
}
bool GameHost::destroy_planet(uint64_t id){
    if(services_->has_planet_assets(id)||services_->planetary_engineering_.references_planet(id)||
       services_->property_.references_planet(id)||!directory_.remove_planet(id))return false;
    services_->offline_.forget_planet(id);
    return true;
}

std::optional<WorldServices::Fact> WorldServices::survey(const InstanceBinding& who,uint32_t discovery)const{
    if(!host_.current(who)||host_.instance_busy(who.address.instance_id))return {};
    const auto planet=host_.directory_.mounts().at(who.address.instance_id).planet_id;
    if(host_.directory_.kind(who.address.instance_id)!=SceneKind::surface)return {};
    return exploration_.find(who.character_id,planet,discovery);
}
std::optional<WorldServices::Fact> WorldServices::discovery(uint64_t id)const{return exploration_.fact(id);}

WorldServices::Access WorldServices::access(uint64_t player,uint64_t planet,Action action,uint64_t principal)const{
    return property_.evaluate_access({host_.directory_,social_,host_.organizations(),diplomacy_},
                                     {player,planet,action,principal});
}
std::optional<WorldServices::Quote> WorldServices::planet_quote(const InstanceBinding& who,uint64_t planet)const{
    const auto& rules=host_.rules_.config();
    const auto& directory=host_.directory_;
    if(!host_.current(who)||!rules.allow_claim||directory.owned_count(who.player_id)>=rules.max_owned_planets||
       !access(who.player_id,planet,Action::purchase).allowed||
       directory.placements().at(planet).universe_id!=who.address.universe_id)return {};
    return Quote{who.character_id,0,rules.purchase_price,directory.revision(),planet,payments::Purpose::planet};
}
bool WorldServices::buy_planet(const InstanceBinding& who,uint64_t request,const Quote& quote){
    auto* domain=host_.writable_character(who);
    if(!domain||commerce_.freight(request)||quote.payer!=who.character_id||quote.purpose!=payments::Purpose::planet||
       host_.directory_.character_owner(who.character_id)!=who.player_id)return false;
    if(const auto prior=payments_.receipt(request))
        return prior->operation==payments::Operation::payment&&prior->quote==quote;
    const auto current=planet_quote(who,quote.subject);
    if(!current||*current!=quote)return false;
    auto ledger=payments_;
    const auto plan=ledger.plan_payment(request,quote,*current,domain->capture(who.character_id).gold);
    if(!plan||plan->replayed)return false;
    // 先在候选目录核准产权和首个家园。扣款成功后只交换已准备好的状态。
    auto candidate=host_.directory_;
    const auto permission=access(who.player_id,quote.subject,Action::purchase);
    if(!property_.purchase(candidate,{host_.directory_,social_,host_.organizations(),diplomacy_},permission))return false;
    if(!candidate.home(who.player_id)&&!candidate.set_home(who.player_id,quote.subject))return false;
    if(!domain->settle_gold(who.character_id,plan->payer_before,plan->payer_after))return false;
    host_.directory_=std::move(candidate);
    payments_=std::move(ledger);
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::safety(const InstanceBinding& who,uint64_t planet,bool enable){
    const bool in_combat=law_enforcement_.in_combat(who.player_id)||warfare_.active_for(who.player_id).has_value();
    return host_.writable_character(who)&&property_.declare_safety(host_.directory_,who.player_id,planet,enable,
        host_.tick_,host_.rules_.config().declaration_wait_ticks,in_combat);
}
bool WorldServices::delegate(const InstanceBinding& who,uint64_t planet,uint64_t agent,Action action,bool grant){
    return host_.writable_character(who)&&property_.delegate(host_.directory_,who.player_id,planet,agent,action,grant);
}
}
