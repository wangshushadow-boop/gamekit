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
    return dungeons_.view(who,*team);
}
bool WorldServices::interact_challenge(const InstanceBinding& who,uint64_t generation,uint64_t target){
    const auto team=challenge_party(who);
    if(!team)return false;
    const auto at=host_.character_location(who.character_id);
    if(!at||!dungeons_.interact(who,*team,generation,target,std::get<CartesianPose>(at->placement).position))
        return false;
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::claim_challenge(const InstanceBinding& who,uint64_t generation){
    auto* domain=host_.writable_character(who);
    const auto team=membership(who.player_id);
    if(!domain||!team||!team->party||host_.directory_.kind(who.address.instance_id)!=SceneKind::dungeon)return false;
    // 领奖时队友可以离线，只复核本人的队籍、入场名单与代次。
    const auto berry=host_.documents_.rules.at("items")["inventory"]["roles"]["berry"].as<std::string>();
    if(!dungeons_.claim(who,{team->party,social_.party_members(team->party)},generation,[&]{
        return domain->grant_item(who.character_id,berry,1);
    }))return false;
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::reset_challenge(const InstanceBinding& who,uint64_t generation){
    const auto team=challenge_party(who);
    if(!team||!dungeons_.reset(who,*team,generation))return false;
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::claim_event(const InstanceBinding& who,uint64_t id,uint64_t round){
    auto* domain=host_.writable_character(who);
    if(!domain)return false;
    // 每点贡献兑换一枚金币，超过余额上限时保留领取资格。
    const auto balance=domain->capture(who.character_id).gold;
    if(!world_events_.claim(id,round,who.player_id,[&](uint64_t amount){
        return amount<=UINT64_MAX-balance&&domain->settle_gold(who.character_id,balance,balance+amount);
    }))return false;
    ++checkpoint_revision_;
    return true;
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
