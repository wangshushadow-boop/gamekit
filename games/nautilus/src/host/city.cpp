#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include <random>
#include "nautilus/world_services.hpp"

namespace nautilus {
uint64_t WorldServices::survey_day()const{
    constexpr uint64_t day_ticks=24*60*60*simulation_hz;
    return 1+host_.tick_/day_ticks;
}
std::optional<business::expedition::quests::JournalView> WorldServices::journal(const InstanceBinding& who)const{
    if(!host_.current(who))return {};
    return quests_.journal(who.character_id);
}
std::pair<QuestReward,business::expedition::quests::Sample> WorldServices::sample_terms()const{
    const auto roles=host_.documents_.rules.at("items")["inventory"]["roles"];
    return {{roles["seed"].as<std::string>(),2},{roles["wood"].as<std::string>(),1}};
}
std::vector<business::civilization::city_services::ServiceView> WorldServices::venues(const InstanceBinding& who)const{
    if(!host_.current(who)||host_.directory_.kind(who.address.instance_id)!=SceneKind::interior)return {};
    return city_services_.venues(who);
}
bool WorldServices::publish_venue(Venue venue){
    if(!host_.directory_.valid_address(venue.address)||host_.directory_.kind(venue.address.instance_id)!=SceneKind::interior||
       host_.directory_.mounts().at(venue.address.instance_id).planet_id)return false;
    return city_services_.publish(venue);
}
std::optional<business::civilization::city_services::ServiceView> WorldServices::venue(
    const InstanceBinding& who,uint64_t id,uint64_t session)const{
    if(!host_.current(who))return {};
    auto view=city_services_.view(id,who.character_id,session);
    if(!view||view->venue.address!=who.address)return {};
    return view;
}
bool WorldServices::reserve(const InstanceBinding& who,uint64_t venue,uint64_t duration){
    return host_.writable_character(who)&&city_services_.reserve(who,
        {who.address,host_.rules_.config().line_capacity,false},venue,host_.tick_,duration);
}
bool WorldServices::accept_challenge(const InstanceBinding& who,uint64_t desk,InstanceAddress dungeon){
    const auto hall=venue(who,desk);
    if(!hall||!hall->venue.open||hall->venue.fee||
       hall->venue.kind!=business::civilization::city_services::Kind::quests||
       !host_.writable_character(who)||dungeon.universe_id!=who.address.universe_id||
       !host_.directory_.valid_address(dungeon)||host_.directory_.kind(dungeon.instance_id)!=SceneKind::dungeon)
        return false;
    const auto team=membership(who.player_id);
    if(!team||team->party!=who.player_id||
       !dungeons_.accept(dungeon,{team->party,social_.party_members(team->party)}))return false;
    ++checkpoint_revision_;
    return true;
}
std::optional<WorldServices::VisitResult> WorldServices::visit(const InstanceBinding& who,Visit request){
    auto* domain=host_.writable_character(who);
    if(!domain||commerce_.freight(request.session)||
       host_.directory_.kind(who.address.instance_id)!=SceneKind::interior)return {};
    auto city=city_services_;
    auto ledger=payments_;
    const auto result=city.plan_service(who,{who.address,host_.rules_.config().line_capacity,false},
        request,host_.tick_,std::random_device{}(),ledger,domain->capture(who.character_id).gold);
    if(!result||result->replayed)return result;
    if(result->payment&&!domain->settle_gold(who.character_id,result->payment->payer_before,
                                            result->payment->payer_after))return {};
    city_services_=std::move(city);
    payments_=std::move(ledger);
    ++checkpoint_revision_;
    return result;
}
}
