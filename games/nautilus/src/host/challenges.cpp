#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
std::optional<business::expedition::dungeons::Party> WorldServices::challenge_party(const InstanceBinding& who)const{
    if(!host_.current(who)||host_.instance_busy(who.address.instance_id)||
       host_.directory_.kind(who.address.instance_id)!=SceneKind::dungeon)return {};
    const auto team=membership(who.player_id);
    if(!team||!team->party)return {};
    auto members=social_.party_members(team->party);
    for(auto id:members){
        const auto it=host_.online_.find(id);
        if(it==host_.online_.end()||it->second.address!=who.address)return {};
    }
    return business::expedition::dungeons::Party{team->party,std::move(members)};
}
std::optional<WorldServices::Challenge> WorldServices::enter_challenge(const InstanceBinding& who){
    const auto team=challenge_party(who);
    if(!team)return {};
    auto view=dungeons_.enter(who,*team);
    if(view)++checkpoint_revision_;
    return view;
}
bool WorldServices::advance_challenge(const InstanceBinding& who,uint64_t generation,uint64_t target,uint64_t fact){
    const auto team=challenge_party(who);
    return team&&dungeons_.advance_challenge(who,*team,generation,target,fact);
}
bool WorldServices::reset_challenge(const InstanceBinding& who,uint64_t generation){
    const auto team=challenge_party(who);
    return team&&dungeons_.reset(who,*team,generation);
}

std::optional<WorldServices::Incident> WorldServices::report_invasion(const InstanceBinding& attacker,
                                                                      uint64_t planet,uint64_t incident){
    if(!host_.writable_character(attacker))return {};
    const auto& rules=host_.rules_.config();
    const auto permit=access(attacker.player_id,planet,Action::attack);
    return law_enforcement_.report_invasion(property_,{host_.directory_,social_,host_.organizations(),diplomacy_},
        permit,incident,{rules.police_delay_ticks,rules.police_count,rules.police_level,rules.police_strength});
}
std::vector<WorldServices::Incident> WorldServices::reinforcements()const{return law_enforcement_.due();}
}
