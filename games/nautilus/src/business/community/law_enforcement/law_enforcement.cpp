#include "nautilus/business/community/law_enforcement.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include <algorithm>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::community::law_enforcement {
namespace {

bool active(const IncidentView& incident){
    return incident.status==Status::pending||incident.status==Status::dispatched;
}

bool involved(const IncidentView& incident,uint64_t player){
    return player&&(incident.owner==player||incident.attacker==player||incident.principal==player);
}

bool valid(const Disposition& decision){
    return decision.wanted||decision==Disposition{};
}

bool valid(const Policy& policy){
    return policy.delay_ticks&&policy.delay_ticks<=UINT32_MAX&&policy.count&&policy.count<=64&&
           policy.level&&policy.level<=100&&policy.strength&&policy.strength<=100;
}

} // namespace

bool Service::advance(uint64_t tick){
    if(tick<now_)return false;
    now_=tick;
    return true;
}

bool Service::insert(IncidentView v){
    if(v.response_id!=incidents_.size()+1||!v.planet||!v.incident||!v.owner||!v.attacker||
       v.attacker==v.owner||v.principal==v.owner)return false;
    if(v.first_invasion_tick>now_||v.policy.delay_ticks>UINT64_MAX-v.first_invasion_tick||
       (!incidents_.empty()&&incidents_.back().first_invasion_tick>v.first_invasion_tick))return false;
    if(!valid(v.policy)||!valid(v.disposition))return false;
    v.arrival=v.first_invasion_tick+v.policy.delay_ticks;
    if(v.status<Status::pending||v.status>Status::settled||(v.status==Status::dispatched&&v.arrival>now_)||
       (active(v)&&v.disposition.wanted)||(v.status==Status::settled&&!v.disposition.wanted))return false;
    if(!responses_.emplace(std::pair{v.planet,v.incident},v.response_id).second)return false;
    if(v.status==Status::pending)pending_.emplace(v.arrival,v.response_id);
    incidents_.push_back(v);
    return true;
}

std::optional<IncidentView> Service::report_invasion(const property::Service& property,
        const property::Context& context,const property::AccessDecision& decision,uint64_t incident,Policy policy){
    const auto [actor,planet,action,principal]=decision.request;
    if(action!=property::Action::attack&&action!=property::Action::damage&&action!=property::Action::collision)
        return {};
    if(now_!=context.diplomacy.now()||!property.revalidate(context,decision))return {};
    // 同一轮按目标去重，后续命中不能改写首报时的警力、责任人和期限。
    const auto it=responses_.find({planet,incident});
    if(it!=responses_.end())return incident_view(it->second);
    if(!insert({incidents_.size()+1,planet,incident,context.directory.owner(planet),
                actor,principal,now_,0,policy}))return {};
    return incidents_.back();
}

std::optional<IncidentView> Service::incident_view(uint64_t response_id)const{
    if(!response_id||response_id>incidents_.size())return {};
    return incidents_[response_id-1];
}

uint64_t Service::next_incident(uint64_t planet)const{
    // 撤离也保留首次报案回执，后续入侵必须使用新轮次。
    auto it=responses_.upper_bound({planet,UINT64_MAX});
    if(it==responses_.begin()||(--it)->first.first!=planet)return 1;
    return it->first.second+1;
}

std::vector<IncidentView> Service::due()const{
    std::vector<IncidentView> result;
    for(const auto& [arrival,id]:pending_){
        if(arrival>now_)break;
        result.push_back(incidents_[id-1]);
    }
    return result;
}

bool Service::confirm_dispatch(uint64_t response_id){
    if(!response_id||response_id>incidents_.size())return false;
    auto& v=incidents_[response_id-1];
    if(v.arrival>now_||v.status!=Status::pending)return false;
    pending_.erase({v.arrival,response_id});
    v.status=Status::dispatched;
    return true;
}

bool Service::in_combat(uint64_t player)const{
    return std::ranges::any_of(incidents_,[&](const auto& v){return active(v)&&involved(v,player);});
}

bool Service::under_attack(uint64_t planet)const{
    return std::ranges::any_of(incidents_,[&](const auto& v){return active(v)&&v.planet==planet;});
}

bool Service::resolve(uint64_t response_id,Disposition decision){
    if(!response_id||response_id>incidents_.size()||!valid(decision))return false;
    auto& v=incidents_[response_id-1];
    if(!active(v))return false;
    pending_.erase({v.arrival,response_id});
    v.status=Status::closed;
    v.disposition=decision;
    return true;
}

bool Service::settle(uint64_t response_id){
    if(!response_id||response_id>incidents_.size())return false;
    auto& v=incidents_[response_id-1];
    if(v.status!=Status::closed||!v.disposition.wanted)return false;
    v.status=Status::settled;
    return true;
}

uint32_t Service::wanted_level(uint64_t player)const{
    // 从尚未履行的处置决定汇总，结清单案不影响其他案件。
    gamekit::reputation::Reputation wanted({0,UINT32_MAX});
    for(const auto& v:incidents_)
        if(v.status==Status::closed&&v.attacker==player)wanted.adjust(v.disposition.wanted);
    return static_cast<uint32_t>(wanted.score());
}

bool Service::references(uint64_t player)const{
    return std::ranges::any_of(incidents_,[&](const auto& v){return involved(v,player);});
}

bool Service::references_planet(uint64_t planet)const{
    return std::ranges::any_of(incidents_,[&](const auto& v){return v.planet==planet;});
}

bool Service::valid_for(const WorldDirectory& world)const{
    for(const auto& v:incidents_){
        if(!world.players().contains(v.owner)||!world.players().contains(v.attacker)||
           (v.principal&&!world.players().contains(v.principal))||!world.planets().contains(v.planet)||
           world.planets().at(v.planet).public_access)return false;
        if(active(v)&&(!world.placements().contains(v.planet)||world.owner(v.planet)!=v.owner))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node result,rows(YAML::NodeType::Sequence);
    result["now"]=now_;
    for(const auto& v:incidents_){
        YAML::Node row;
        row["response_id"]=v.response_id;
        row["planet"]=v.planet;
        row["incident"]=v.incident;
        row["owner"]=v.owner;
        row["attacker"]=v.attacker;
        row["principal"]=v.principal;
        row["first_invasion_tick"]=v.first_invasion_tick;
        row["delay_ticks"]=v.policy.delay_ticks;
        row["count"]=v.policy.count;
        row["level"]=v.policy.level;
        row["strength"]=v.policy.strength;
        row["status"]=static_cast<int>(v.status);
        row["wanted"]=v.disposition.wanted;
        row["bounty"]=v.disposition.bounty;
        row["fine"]=v.disposition.fine;
        row["jail_ticks"]=v.disposition.jail_ticks;
        row["compensation"]=v.disposition.compensation;
        rows.push_back(row);
    }
    result["incidents"]=rows;
    return result;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=2||!snapshot["incidents"].IsSequence())return false;
        candidate.now_=snapshot["now"].as<uint64_t>();
        for(const auto& row:snapshot["incidents"]){
            if(!row.IsMap()||row.size()!=17)return false;
            const auto first=row["first_invasion_tick"].as<uint64_t>();
            const Policy policy{row["delay_ticks"].as<uint64_t>(),row["count"].as<uint32_t>(),
                                row["level"].as<uint32_t>(),row["strength"].as<uint32_t>()};
            const Disposition decision{row["wanted"].as<uint32_t>(),row["bounty"].as<uint64_t>(),
                row["fine"].as<uint64_t>(),row["jail_ticks"].as<uint64_t>(),row["compensation"].as<uint64_t>()};
            if(!candidate.insert({row["response_id"].as<uint64_t>(),row["planet"].as<uint64_t>(),
                row["incident"].as<uint64_t>(),row["owner"].as<uint64_t>(),row["attacker"].as<uint64_t>(),
                row["principal"].as<uint64_t>(),first,0,policy,
                static_cast<Status>(row["status"].as<int>()),decision}))return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::community::law_enforcement
