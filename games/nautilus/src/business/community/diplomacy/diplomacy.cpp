#include "nautilus/business/community/diplomacy.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include <algorithm>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::community::diplomacy {
namespace {
using gamekit::faction::Direction;

gamekit::faction::RelationRule bilateral(Relation relation){
    return {"a","b",relation,Direction::both};
}

bool authorized(const WorldDirectory& world,const social::Service& social,const OrganizationManager& guilds,
                uint64_t guild,const social::MembershipView& consent){
    return consent.guild==guild&&world.players().contains(consent.player)&&guilds.leader(consent.player)&&
           social.membership_view(consent.player,guilds)==consent;
}
}

RelationView Service::Agreement::view()const{
    const auto snapshot=relations.capture();
    const auto base=snapshot.rules.empty()?Relation::neutral:snapshot.rules.front().relation;
    const auto until=snapshot.overrides.empty()?0:snapshot.overrides.front().expires_at;
    return {relations.relation("a","b"),base,revision,until,declared_by,trade};
}

RelationView Service::relation_view(uint64_t first,uint64_t second)const{
    const auto it=agreements_.find(std::minmax(first,second));
    return it==agreements_.end()?RelationView{}:it->second.view();
}

std::optional<Service::Agreement> Service::prepare(const WorldDirectory& world,const social::Service& social,
    const OrganizationManager& guilds,const Treaty& treaty)const{
    const auto& [first,second,term,until,revision,proposer,partner]=treaty;
    if(first==second||!guilds.contains(second)||!authorized(world,social,guilds,first,proposer))return {};
    if(term==Term::war){
        if(partner!=social::MembershipView{})return {};
    }else if(!authorized(world,social,guilds,second,partner))return {};
    const auto it=agreements_.find(std::minmax(first,second));
    auto next=it==agreements_.end()?Agreement{}:it->second;
    const auto before=next.view();
    // 预留一次到期推进的版本。停战期间签订的新基础协议不能提前解除停战。
    if(revision!=before.revision||revision>=UINT64_MAX-2||
       (term!=Term::truce&&until)||!next.relations.advance(now_))return {};
    switch(term){
        case Term::trade:
            if(before.trade||before.base==Relation::hostile)return {};
            next.trade=true;
            break;
        case Term::truce:
            if(until<=before.expires_at||!next.relations.set_override(bilateral(Relation::neutral),until))return {};
            break;
        case Term::war:
        case Term::alliance:
        case Term::peace:{
            const auto base=term==Term::war?Relation::hostile:
                            term==Term::alliance?Relation::friendly:Relation::neutral;
            if(base==before.base||!next.relations.apply_config({bilateral(base)}))return {};
            next.declared_by=term==Term::war?first:0;
            if(term==Term::war)next.trade=false;
            break;
        }
        default:return {};
    }
    ++next.revision;
    return next;
}

std::optional<Change> Service::plan_treaty(const WorldDirectory& world,const social::Service& social,
    const OrganizationManager& guilds,const Treaty& treaty)const{
    const auto next=prepare(world,social,guilds,treaty);
    if(!next)return {};
    return Change{treaty.first,treaty.second,now_,relation_view(treaty.first,treaty.second),next->view()};
}

bool Service::sign(const WorldDirectory& world,const social::Service& social,const OrganizationManager& guilds,
    const Treaty& treaty,std::vector<Change>* changes){
    auto next=prepare(world,social,guilds,treaty);
    if(!next)return false;
    const Pair pair=std::minmax(treaty.first,treaty.second);
    const auto before=relation_view(treaty.first,treaty.second);
    if(changes)*changes={{treaty.first,treaty.second,now_,before,next->view()}};
    if(treaty.term==Term::truce){
        expirations_.emplace(treaty.expires_at,pair);
        if(before.expires_at)expirations_.erase({before.expires_at,pair});
    }
    agreements_.insert_or_assign(pair,std::move(*next));
    return true;
}

bool Service::advance(uint64_t tick,std::vector<Change>* changes){
    if(tick<now_)return false;
    if(changes)changes->clear();
    // 无到期协议时只检查队首。跨步通知使用实际到期刻度。
    while(!expirations_.empty()&&expirations_.begin()->first<=tick){
        const auto& [expiry,pair]=*expirations_.begin();
        auto& agreement=agreements_.at(pair);
        const auto before=agreement.view();
        if(!agreement.relations.advance(expiry))return false;
        ++agreement.revision;
        if(changes)changes->push_back({pair.first,pair.second,expiry,before,agreement.view()});
        expirations_.erase(expirations_.begin());
    }
    now_=tick;
    return true;
}

bool Service::apply_control(const WorldDirectory& world,const OrganizationManager& guilds,ControlResult result){
    const auto [planet,post,round,guild]=result;
    if(!post||!round||!world.placements().contains(planet)||(guild&&!guilds.contains(guild)))return false;
    const Pair key{planet,post};
    const auto it=controls_.find(key);
    if(it!=controls_.end()&&round<=it->second.round)
        return round==it->second.round&&guild==it->second.guild;
    controls_[key]={round,guild};
    return true;
}

uint64_t Service::influence(const WorldDirectory& world,uint64_t universe,uint64_t guild)const{
    if(!guild)return 0;
    // 按当前星图汇总公会控制的据点数，星球迁移后不保留旧星域加成。
    uint64_t count=0;
    for(const auto& [key,control]:controls_)
        if(control.guild==guild&&world.lookup_destination(universe,key.first,0))++count;
    return count;
}

bool Service::references_planet(uint64_t planet)const{
    const auto it=controls_.lower_bound({planet,0});
    return it!=controls_.end()&&it->first.first==planet;
}

bool Service::valid_for(const WorldDirectory& world,const OrganizationManager& guilds)const{
    for(const auto& [pair,agreement]:agreements_)
        if(!guilds.contains(pair.first)||!guilds.contains(pair.second))return false;
    for(const auto& [key,control]:controls_)
        if(!world.placements().contains(key.first)||(control.guild&&!guilds.contains(control.guild)))return false;
    return true;
}

YAML::Node Service::save()const{
    YAML::Node result;
    result["now"]=now_;
    YAML::Node agreements(YAML::NodeType::Sequence),controls(YAML::NodeType::Sequence);
    for(const auto& [pair,state]:agreements_){
        const auto view=state.view();
        YAML::Node row;
        row["parties"]=pair;
        row["revision"]=view.revision;
        row["base"]=static_cast<unsigned>(view.base);
        row["expires_at"]=view.expires_at;
        row["declared_by"]=view.declared_by;
        row["trade"]=view.trade;
        agreements.push_back(row);
    }
    for(const auto& [key,control]:controls_){
        YAML::Node row;
        row["site"]=key;
        row["round"]=control.round;
        row["guild"]=control.guild;
        controls.push_back(row);
    }
    result["agreements"]=agreements;
    result["controls"]=controls;
    return result;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=3||!snapshot["agreements"].IsSequence()||
           !snapshot["controls"].IsSequence())return false;
        candidate.now_=snapshot["now"].as<uint64_t>();
        for(const auto& row:snapshot["agreements"]){
            if(!row.IsMap()||row.size()!=6)return false;
            const auto pair=row["parties"].as<Pair>();
            const auto base=row["base"].as<unsigned>();
            const auto until=row["expires_at"].as<uint64_t>();
            if(!pair.first||pair.first>=pair.second||base>static_cast<unsigned>(Relation::hostile))return false;
            Agreement state;
            state.revision=row["revision"].as<uint64_t>();
            state.declared_by=row["declared_by"].as<uint64_t>();
            state.trade=row["trade"].as<bool>();
            if(state.revision<2||state.revision>=UINT64_MAX-(until!=0))return false;
            if(base==static_cast<unsigned>(Relation::hostile)){
                if(state.trade||(state.declared_by!=pair.first&&state.declared_by!=pair.second))return false;
            }else if(state.declared_by)return false;
            if(!state.relations.advance(candidate.now_)||
               !state.relations.apply_config({bilateral(static_cast<Relation>(base))}))return false;
            if(until){
                if(!state.relations.set_override(bilateral(Relation::neutral),until))return false;
                candidate.expirations_.emplace(until,pair);
            }
            if(!candidate.agreements_.emplace(pair,std::move(state)).second)return false;
        }
        for(const auto& row:snapshot["controls"]){
            if(!row.IsMap()||row.size()!=3)return false;
            const auto key=row["site"].as<Pair>();
            Control control{row["round"].as<uint64_t>(),row["guild"].as<uint64_t>()};
            if(!key.first||!key.second||!control.round||!candidate.controls_.emplace(key,control).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::community::diplomacy
