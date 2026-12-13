#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
namespace war=business::community::warfare;
std::optional<WorldServices::Contest> WorldServices::contest(uint64_t planet,uint64_t post)const{
    return warfare_.contest_view(planet,post);
}
std::optional<WorldServices::Incident> WorldServices::incident(uint64_t response_id)const{
    return law_enforcement_.incident_view(response_id);
}
bool WorldServices::can_invade(uint64_t attacker,uint64_t planet)const{
    // 已提交、即将生效的声明也须拦截，避免战斗途中失去伤害许可。
    if(!access(attacker,planet,Action::attack).allowed||property_.protected_planet(planet,UINT64_MAX))return false;
    for(const auto& [body,player]:host_.directory_.owners())
        if(player==attacker&&property_.protected_planet(body,UINT64_MAX))return false;
    return true;
}

bool WorldServices::withdraw_invasion(const InstanceBinding& who,uint64_t response){
    const auto battle=active_contest(who.player_id);
    if(!response||!host_.writable_character(who)||!battle||battle->response_id!=response)return false;
    const auto other=battle->owner==who.player_id?battle->attacker:battle->owner;
    if(battle->landed&&host_.online_.contains(other))return false;
    auto police=law_enforcement_;
    if(!police.resolve(response,{})||!warfare_.cancel_invasion(battle->target))return false;
    law_enforcement_=std::move(police);
    ++checkpoint_revision_;
    prepare_battles();
    return true;
}

bool WorldServices::open_contest(Target target,std::span<const InstanceBinding> members){
    const auto& directory=host_.directory_;
    const auto at=directory.mounts().find(target.instance);
    if(at==directory.mounts().end()||!target.planet||at->second.planet_id!=target.planet||
       directory.kind(target.instance)!=SceneKind::surface||members.size()<2)return false;
    const auto from=members.front().address;
    const auto owner=directory.owner(target.planet);
    const bool landed=from.instance_id==target.instance;
    if(!landed){
        // 只允许同一太空实例的两名驾驶员在通往被袭星球的航段遭遇。
        if(!owner||members.size()!=2||members.back().player_id!=owner||
           !directory.valid_address(from)||directory.kind(from.instance_id)!=SceneKind::space||
           !space_travel_.direct_route(from,{at->second.universe_id,target.instance}))return false;
    }
    std::vector<war::Participant> players;
    for(const auto& member:members){
        if(member.address!=from||!host_.writable_character(member)||
           host_.capture_character(member.character_id).hp<=0)return false;
        const auto aboard=vehicles_.aboard(member.character_id);
        if(landed&&aboard)return false;
        if(!landed){
            const auto vessel=ship(aboard);
            if(!vessel||vessel->address!=from||vessel->driver()!=member.character_id)return false;
        }
        const auto team=membership(member.player_id);
        if(!team)return false;
        players.push_back({member.player_id,team->guild,team->party});
    }
    if(!owner){
        // 仅在宿主开设的公共据点争夺控制权，不授予星球产权或仓储权限。
        if(!directory.planets().at(target.planet).public_access||!warfare_.begin(target,std::move(players)))return false;
    }else{
        if(members.size()!=2)return false;
        const auto attacker=members.front().player_id==owner?members.back().player_id:members.front().player_id;
        const auto permit=access(attacker,target.planet,Action::attack);
        const business::community::property::Context context{directory,social_,host_.organizations(),diplomacy_};
        const auto before=contest(target.planet,target.post);
        if(before&&!before->control){
            // 登陆复核实际成员和最新许可，沿用太空首报的响应编号、警力与期限。
            if(!landed||!warfare_.land(target,players,property_,context,permit,law_enforcement_))return false;
        }else{
            if(!can_invade(attacker,target.planet))return false;
            auto police=law_enforcement_;
            const auto& rules=host_.rules_.config();
            const auto report=police.report_invasion(property_,context,permit,target.round,
                {rules.police_delay_ticks,rules.police_count,rules.police_level,rules.police_strength});
            if(!report||!warfare_.begin_invasion(target,std::move(players),property_,context,permit,police,
                                                 report->response_id,landed))return false;
            law_enforcement_=std::move(police);
        }
    }
    ++checkpoint_revision_;
    prepare_battles();
    return true;
}

bool WorldServices::record_defeat(Target target,uint64_t fact,const InstanceBinding& victor,const InstanceBinding& defeated){
    if(!host_.writable_character(victor)||!host_.writable_character(defeated)||
       victor.address!=defeated.address||victor.address.instance_id!=target.instance)return false;
    const auto before=contest(target.planet,target.post);
    if(!before||before->target!=target||before->control)return false;
    for(const auto& participant:before->participants){
        const auto team=membership(participant.player);
        if(!team||team->guild!=participant.guild||team->party!=participant.party)return false;
    }
    auto battle=warfare_;
    const war::Fact outcome{fact,victor.player_id,defeated.player_id};
    std::optional<Contest> next;
    if(before->response_id){
        const auto action=victor.player_id==before->owner?Action::defend:Action::damage;
        const auto permit=access(victor.player_id,target.planet,action);
        next=battle.advance_contest(target,outcome,property_,
            {host_.directory_,social_,host_.organizations(),diplomacy_},permit,law_enforcement_);
    }else next=battle.advance_contest(target,outcome);
    if(!next)return false;
    if(next->control){
        auto police=law_enforcement_;
        if(before->response_id&&!police.resolve(before->response_id,{}))return false;
        if(!diplomacy_.apply_control(host_.directory_,host_.organizations(),*next->control))return false;
        law_enforcement_=std::move(police);
    }
    warfare_=std::move(battle);
    ++checkpoint_revision_;
    return true;
}
}
