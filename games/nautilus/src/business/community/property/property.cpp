#include "nautilus/business/community/property.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus::business::community::property {
namespace acl=gamekit::access_control;

uint32_t Service::permission(Action action){
    switch(action){
        case Action::land:return land;
        case Action::build:return build;
        case Action::terraform:return terraform;
        case Action::defend:return defend;
        default:return 0;
    }
}

namespace {
bool for_sale(const WorldDirectory& directory,const Request& request){
    const auto planet=request.planet;
    return !request.principal&&directory.players().contains(request.actor)&&directory.placements().contains(planet)&&
           !directory.planets().at(planet).public_access&&!directory.owner(planet);
}
}

AccessDecision Service::evaluate_access(const Context& context,Request request)const{
    const auto& [directory,social,guilds,diplomacy]=context;
    const auto [actor,planet,action,principal]=request;
    const auto now=diplomacy.now();
    AccessDecision decision{request};
    decision.directory_revision=directory.revision();
    decision.revision=revision_;
    auto finish=[&](Reason reason){
        decision.allowed=reason==Reason::none;
        decision.reason=reason;
        return decision;
    };
    if(now==UINT64_MAX||!directory.players().contains(actor)||!directory.placements().contains(planet)||
       (principal&&!directory.players().contains(principal)))return decision;
    decision.expires_at=now+1;
    const auto member=social.membership_view(actor,guilds);
    decision.membership_revision=member.revision;
    if(action==Action::purchase)return finish(for_sale(directory,request)?Reason::none:Reason::unavailable);

    const auto owner=directory.owner(planet);
    if(const auto right=permission(action)){
        if(!owner){
            // 开放建设只赋予选址资格，建筑和仓库授权仍按各自资产判定。
            const bool buildable=action==Action::build&&directory.planets().at(planet).public_access;
            return finish(action==Action::land||buildable?Reason::none:Reason::unauthorized);
        }
        const auto* policy=access_.policy(planet);
        auto authorized=[&](uint64_t player){
            return player==owner||(policy&&policy->owner==owner&&access_.allows(planet,{player},right));
        };
        return finish(authorized(actor)&&(!principal||authorized(principal))?Reason::none:Reason::unauthorized);
    }
    if(action!=Action::attack&&action!=Action::damage&&action!=Action::collision)return decision;
    // 无主争夺由当地规则裁决。公开安全区及未定义的攻防操作一律不放行。
    if(!owner)return finish(Reason::unavailable);
    if(owner==actor||owner==principal)return finish(Reason::friendly);
    // 目标逐星保护；行动人或委托人在任一星球发布有效声明，就不能主动进攻。
    const auto target=declarations_.find(planet);
    if(target!=declarations_.end()&&target->second.owner==owner&&target->second.active(now))
        return finish(Reason::protected_target);
    for(const auto& [id,declaration]:declarations_)
        if((declaration.owner==actor||declaration.owner==principal)&&declaration.active(now)&&
           directory.owner(id)==declaration.owner)return finish(Reason::protected_attacker);

    const auto defender=social.membership_view(owner,guilds);
    auto conflict=[&](const social::MembershipView& attacker,uint64_t& revision){
        if((attacker.party&&attacker.party==defender.party)||(attacker.guild&&attacker.guild==defender.guild))
            return Reason::friendly;
        if(!attacker.guild||!defender.guild)return Reason::none;
        const auto relation=diplomacy.relation_view(attacker.guild,defender.guild);
        revision=relation.revision;
        if(relation.expires_at>now)return Reason::truce;
        return relation.relation==diplomacy::Relation::friendly?Reason::friendly:Reason::none;
    };
    auto reason=conflict(member,decision.relation_revision);
    if(reason==Reason::none&&principal)
        reason=conflict(social.membership_view(principal,guilds),decision.principal_relation_revision);
    return finish(reason);
}

bool Service::revalidate(const Context& context,const AccessDecision& decision)const{
    return decision.allowed&&evaluate_access(context,decision.request)==decision;
}

bool Service::purchase(WorldDirectory& directory,const Context& context,const AccessDecision& decision)const{
    const auto& request=decision.request;
    return request.action==Action::purchase&&revalidate(context,decision)&&
           decision.directory_revision==directory.revision()&&for_sale(directory,request)&&
           directory.own_planet(request.planet,request.actor);
}

bool Service::delegate(const WorldDirectory& directory,uint64_t owner,uint64_t planet,uint64_t agent,
                       Action action,bool grant){
    const auto right=permission(action);
    if(!right||!owner||directory.owner(planet)!=owner||owner==agent||!directory.players().contains(agent)||
       revision_>=UINT64_MAX-1)return false;
    const auto before=access_.permissions(planet,{agent});
    if(acl::allows(before,right)==grant)return false;
    if(!access_.policy(planet)&&access_.create(planet,acl::AccessScope::private_access,owner)!=acl::Error::none)
        return false;
    const auto* policy=access_.policy(planet);
    const auto after=grant?before|right:before&~right;
    const auto error=after?access_.grant(planet,{owner},policy->revision,agent,after)
                          :access_.revoke(planet,{owner},policy->revision,agent);
    if(error!=acl::Error::none)return false;
    if(policy->grants.empty())(void)access_.remove(planet,policy->revision);
    ++revision_;
    return true;
}

bool Service::declare_safety(const WorldDirectory& directory,uint64_t owner,uint64_t planet,bool enable,
                             uint64_t now,uint64_t wait_ticks,bool in_combat){
    if(!owner||directory.owner(planet)!=owner||(enable&&in_combat)||wait_ticks>=UINT64_MAX-now||
       revision_>=UINT64_MAX-1)return false;
    const auto it=declarations_.find(planet);
    // 等待中不允许重复提交缩短期限。解除生效前，保护和进攻限制仍同时有效。
    if(it==declarations_.end()){
        if(!enable)return false;
    }else if(it->second.owner!=owner||it->second.effective_at>now||it->second.enable==enable)return false;
    declarations_[planet]={owner,now+wait_ticks,enable};
    ++revision_;
    return true;
}

void Service::forget_planet(uint64_t planet){
    if(!references_planet(planet))return;
    declarations_.erase(planet);
    if(const auto* policy=access_.policy(planet))(void)access_.remove(planet,policy->revision);
    if(revision_<UINT64_MAX-1)++revision_;
}

bool Service::references_planet(uint64_t planet)const{
    return declarations_.contains(planet)||access_.policy(planet);
}

bool Service::references(uint64_t player)const{
    for(const auto& [id,declaration]:declarations_)if(declaration.owner==player)return true;
    const auto snapshot=access_.capture();
    for(const auto& [id,policy]:snapshot.policies)if(policy.owner==player||policy.grants.contains(player))return true;
    return false;
}

bool Service::valid_for(const WorldDirectory& directory)const{
    for(const auto& [id,declaration]:declarations_)if(declaration.owner!=directory.owner(id))return false;
    const auto snapshot=access_.capture();
    for(const auto& [id,policy]:snapshot.policies){
        if(policy.owner!=directory.owner(id))return false;
        for(const auto& [agent,rights]:policy.grants)if(!directory.players().contains(agent))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node result;
    result["revision"]=revision_;
    YAML::Node declarations(YAML::NodeType::Sequence),policies(YAML::NodeType::Sequence);
    for(const auto& [id,declaration]:declarations_){
        YAML::Node row;
        row["planet"]=id;
        row["owner"]=declaration.owner;
        row["effective_at"]=declaration.effective_at;
        row["enable"]=declaration.enable;
        declarations.push_back(row);
    }
    const auto snapshot=access_.capture();
    for(const auto& [id,policy]:snapshot.policies){
        YAML::Node row;
        row["planet"]=id;
        row["owner"]=policy.owner;
        row["revision"]=policy.revision;
        for(const auto& [agent,rights]:policy.grants)row["grants"].push_back(std::pair{agent,rights});
        policies.push_back(row);
    }
    result["declarations"]=declarations;
    result["policies"]=policies;
    return result;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    acl::AccessSnapshot access;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=3||!snapshot["declarations"].IsSequence()||
           !snapshot["policies"].IsSequence())return false;
        candidate.revision_=snapshot["revision"].as<uint64_t>();
        if(!candidate.revision_||candidate.revision_==UINT64_MAX)return false;
        auto remaining=candidate.revision_-1;
        for(const auto& row:snapshot["declarations"]){
            if(!row.IsMap()||row.size()!=4)return false;
            const auto id=row["planet"].as<uint64_t>();
            Declaration declaration{row["owner"].as<uint64_t>(),row["effective_at"].as<uint64_t>(),
                                    row["enable"].as<bool>()};
            if(!id||!declaration.owner||declaration.effective_at==UINT64_MAX||
               !candidate.declarations_.emplace(id,declaration).second)return false;
            const auto changes=declaration.enable?1u:2u;
            if(remaining<changes)return false;
            remaining-=changes;
        }
        for(const auto& row:snapshot["policies"]){
            if(!row.IsMap()||row.size()!=4||!row["grants"].IsSequence()||!row["grants"].size())return false;
            const auto id=row["planet"].as<uint64_t>();
            acl::AccessPolicy policy;
            policy.owner=row["owner"].as<uint64_t>();
            policy.revision=row["revision"].as<uint64_t>();
            if(policy.revision<=row["grants"].size()||policy.revision-1>remaining)return false;
            remaining-=policy.revision-1;
            const auto declaration=candidate.declarations_.find(id);
            if(declaration!=candidate.declarations_.end()&&declaration->second.owner!=policy.owner)return false;
            for(const auto& grant:row["grants"])
                if(!policy.grants.emplace(grant.as<std::pair<uint64_t,uint32_t>>()).second)return false;
            if(!access.policies.emplace(id,std::move(policy)).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    if(!candidate.access_.restore(std::move(access)))return false;
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::community::property
