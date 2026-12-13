#include "nautilus/business/expedition/exploration.hpp"
#include "nautilus/ecs/components/character.hpp"
#include "nautilus/planet.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include "gamekit/growth/growth.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::expedition::exploration {

std::vector<nautilus_resource> generate_resources(const Planet& planet,double radius,nautilus_vec3 rock){
    std::vector<nautilus_resource> resources;
    const auto distance=[&](Vec3 a,Vec3 b){return angular(a,b)*radius;};
    // 出生区保留近处两种资源，其余按 Seed 随机分布。
    const double x[]={1.7,-1.7,6,-6},z[]={.8,.8,3,3};
    std::mt19937 rng(planet.seed()^0x4c957f2dU);
    auto rand=[&]{return double(rng())/4294967296.;};
    resources.reserve(NAUTILUS_GENERATED_RESOURCES);
    for(std::size_t i=0;i<NAUTILUS_STARTER_RESOURCES;++i){
        const double jitter=(rand()-.5)*.35;
        const uint32_t kind=i%2?NAUTILUS_STONE:NAUTILUS_WOOD;
        resources.push_back({place(x[i]+jitter,z[i],radius).p,0,kind,0,0});
    }
    for(uint32_t attempts=0;resources.size()<NAUTILUS_GENERATED_RESOURCES&&attempts<20000;++attempts){
        const double y=2*rand()-1,a=2*std::numbers::pi*rand(),w=std::sqrt(std::max(0.,1-y*y));
        const Vec3 p{w*std::cos(a),y,w*std::sin(a)};
        const auto surface=planet.surface(p);
        if(y>.85||surface==NAUTILUS_WATER||surface==NAUTILUS_RIVER||distance(p,rock)<2||
           std::any_of(resources.begin(),resources.end(),[&](const auto& node){return distance(p,node.p)<3;}))continue;
        const auto kind=resources.size()-NAUTILUS_STARTER_RESOURCES/2<planet.ecosystem().wood_nodes?NAUTILUS_WOOD:NAUTILUS_STONE;
        resources.push_back({p,0,static_cast<uint32_t>(kind),0,0});
    }
    if(resources.size()!=NAUTILUS_GENERATED_RESOURCES)throw std::runtime_error("无法生成足够的陆地资源点");
    return resources;
}

std::optional<GatherPlan> plan_gather(Observation observation,double remaining_s,const Config& config){
    if(!observation.character||!std::isfinite(remaining_s)||remaining_s<0)return {};
    const auto& roles=config.items.inventory.roles;
    const auto kind=observation.discovery;
    if(kind!=NAUTILUS_FOUND_WOOD&&kind!=NAUTILUS_FOUND_STONE&&kind!=NAUTILUS_FOUND_BERRY)return {};
    const auto& item=kind==NAUTILUS_FOUND_BERRY?roles.berry:kind==NAUTILUS_FOUND_WOOD?roles.wood:roles.stone;
    const double duration=kind==NAUTILUS_FOUND_BERRY?config.regrow:config.resource_regrow_s;
    if(item.empty()||!std::isfinite(duration)||duration<=0)return {};
    const auto next=gamekit::growth::Cycle(duration).after_harvest(remaining_s);
    if(!next)return {};
    return GatherPlan{observation,item,*next};
}

std::optional<Fact> Service::survey(uint64_t character,uint64_t planet,uint32_t discovery){
    if(!character||!planet||!std::has_single_bit(discovery)||!(discovery&collection_entries))return {};
    auto& record=records_[{planet,discovery}];
    const auto [it,inserted]=record.observers.emplace(character,facts_.size()+1);
    if(inserted){
        if(!record.first)record.first=character;
        facts_.push_back({it->second,character,planet,discovery});
    }
    return fact(it->second);
}

std::optional<Fact> Service::find(uint64_t character,uint64_t planet,uint32_t discovery)const{
    const auto it=records_.find({planet,discovery});
    if(it==records_.end())return {};
    const auto observer=it->second.observers.find(character);
    if(observer==it->second.observers.end())return {};
    return fact(observer->second);
}

std::optional<Fact> Service::fact(uint64_t id)const{
    if(!id||id>facts_.size())return {};
    return facts_[id-1];
}

std::optional<DiscoveryView> Service::view(uint64_t character,uint64_t planet,uint32_t discovery,bool same_party)const{
    const auto it=records_.find({planet,discovery});
    if(!character||it==records_.end())return {};
    const auto& record=it->second;
    const auto granted=record.grants.find(character);
    if(record.scope!=Scope::everyone&&!(same_party&&record.scope==Scope::party)&&
       !record.observers.contains(character)&&granted==record.grants.end())return {};
    const bool can_share=character==record.first||(granted!=record.grants.end()&&granted->second);
    return DiscoveryView{record.first,record.name,record.scope,can_share};
}

bool Service::publish(const Fact& first,std::string name,Scope scope){
    if(fact(first.fact_id)!=first||scope>Scope::everyone||name.size()>96||
       (!name.empty()&&name.find_first_not_of(' ')==std::string::npos)||
       std::ranges::any_of(name,[](unsigned char c){return c<32||c==127;}))return false;
    auto& record=records_.at({first.planet,first.discovery});
    if(first.character!=record.first)return false;
    record.name=std::move(name);
    record.scope=scope;
    return true;
}

bool Service::grant(uint64_t from,uint64_t to,uint64_t planet,uint32_t discovery,bool can_share){
    const auto permission=view(from,planet,discovery);
    if(!permission||!permission->can_share||!to||to==from||to==permission->first_character)return false;
    auto& grants=records_.at({planet,discovery}).grants;
    // 转授者不能覆盖首发现者给其他人的权限。
    if(from!=permission->first_character&&grants.contains(to))return false;
    grants[to]=can_share;
    return true;
}

bool Service::references_character(uint64_t id)const{
    return std::ranges::any_of(records_,[&](const auto& entry){
        return entry.second.observers.contains(id)||entry.second.grants.contains(id);
    });
}

bool Service::references_planet(uint64_t id)const{
    const auto it=records_.lower_bound({id,0});
    return it!=records_.end()&&it->first.first==id;
}

bool Service::valid_for(const std::function<bool(uint64_t)>& valid_character,
                        const std::function<bool(uint64_t)>& valid_planet)const{
    for(const auto& [key,record]:records_){
        if(!valid_planet(key.first))return false;
        for(const auto& observer:record.observers)if(!valid_character(observer.first))return false;
        for(const auto& grant:record.grants)if(!valid_character(grant.first))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node rows(YAML::NodeType::Sequence);
    for(const auto& f:facts_){
        YAML::Node row;
        row["fact_id"]=f.fact_id;
        row["character"]=f.character;
        row["planet"]=f.planet;
        row["discovery"]=f.discovery;
        const auto& record=records_.at({f.planet,f.discovery});
        if(record.first==f.character){
            row["name"]=record.name;
            row["scope"]=static_cast<uint32_t>(record.scope);
            row["grants"]=record.grants;
        }
        rows.push_back(row);
    }
    return rows;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row["fact_id"].as<uint64_t>()!=candidate.facts_.size()+1)return false;
            const auto observation=candidate.survey(row["character"].as<uint64_t>(),row["planet"].as<uint64_t>(),
                                                    row["discovery"].as<uint32_t>());
            if(!observation||observation->fact_id!=row["fact_id"].as<uint64_t>())return false;
            const auto& f=*observation;
            if(candidate.records_.at({f.planet,f.discovery}).first!=f.character){
                if(row.size()!=4)return false;
                continue;
            }
            if(row.size()!=7||!row["name"].IsScalar()||!row["grants"].IsMap()||
               !candidate.publish(f,row["name"].as<std::string>(),static_cast<Scope>(row["scope"].as<uint32_t>())))return false;
            for(const auto& entry:row["grants"])
                if(!candidate.grant(f.character,entry.first.as<uint64_t>(),f.planet,f.discovery,entry.second.as<bool>()))return false;
            if(candidate.records_.at({f.planet,f.discovery}).grants.size()!=row["grants"].size())return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::expedition::exploration
