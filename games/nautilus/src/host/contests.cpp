#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
namespace war=business::community::warfare;
std::optional<WorldServices::Contest> WorldServices::contest(uint64_t planet,uint64_t post)const{
    return warfare_.contest_view(planet,post);
}
bool WorldServices::open_contest(Target target,std::span<const InstanceBinding> members){
    const auto& directory=host_.directory_;
    const auto at=directory.mounts().find(target.instance);
    if(at==directory.mounts().end()||!target.planet||at->second.planet_id!=target.planet||
       directory.kind(target.instance)!=SceneKind::surface||members.size()<2)return false;
    std::vector<war::Participant> players;
    for(const auto& member:members){
        if(member.address.instance_id!=target.instance||!host_.writable_character(member))return false;
        const auto team=membership(member.player_id);
        if(!team)return false;
        players.push_back({member.player_id,team->guild,team->party});
    }
    const auto owner=directory.owner(target.planet);
    if(!owner){
        // 仅在宿主开设的公共据点争夺控制权，不授予星球产权或仓储权限。
        if(!directory.planets().at(target.planet).public_access||!warfare_.begin(target,std::move(players)))return false;
    }else{
        if(members.size()!=2)return false;
        const auto attacker=members.front().player_id==owner?members.back().player_id:members.front().player_id;
        const auto permit=access(attacker,target.planet,Action::attack);
        auto police=law_enforcement_;
        const auto& rules=host_.rules_.config();
        const business::community::property::Context context{directory,social_,host_.organizations(),diplomacy_};
        const auto report=police.report_invasion(property_,context,permit,target.round,
            {rules.police_delay_ticks,rules.police_count,rules.police_level,rules.police_strength});
        if(!report||!warfare_.begin_invasion(target,players,property_,context,permit,police,report->response_id))return false;
        law_enforcement_=std::move(police);
    }
    ++checkpoint_revision_;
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
