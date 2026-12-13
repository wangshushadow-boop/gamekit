#include "rules.hpp"
#include <algorithm>
#include <cmath>

namespace gamekit::character::detail {
bool update_capacities(const ResourceRules& rules,const Attributes& base,Attributes& effective,Attributes& resources){
    // 多种资源可共用容量，先确定所有生命型下限，再统一夹紧。
    for(const auto& [name,rule]:rules){
        if(!rule.vital)continue;
        if(base.at(rule.capacity)<1)return false;
        if(effective.at(rule.capacity)<1)effective.set(rule.capacity,1);
    }
    for(const auto& [name,rule]:rules){
        const float limit=effective.at(rule.capacity);
        if(!resources.contains(name)||resources.at(name)>limit)resources.set(name,limit);
    }
    return true;
}

bool valid_resources(const ResourceRules& rules,const Attributes& effective,const Attributes& saved){
    if(saved.entries().size()!=rules.size())return false;
    for(const auto& [name,value]:saved.entries()){
        const auto it=rules.find(name);
        if(it==rules.end()||!std::isfinite(value)||value<0||value>effective.at(it->second.capacity))return false;
    }
    return true;
}

bool alive(const ResourceRules& rules,const Attributes& resources){
    for(const auto& [name,rule]:rules)
        if(rule.vital&&resources.at(name)<=0)return false;
    return true;
}

Result<ResourceChange> change_resource(const ResourceRules& rules,const Attributes& effective,
                                       Attributes& resources,std::string_view key,float delta){
    const auto it=rules.find(key);
    if(it==rules.end()||!std::isfinite(delta))return {CharacterError::invalid_argument};
    if(!alive(rules,resources))return {CharacterError::invalid_state};
    const double limit=effective.at(it->second.capacity);
    const auto value=static_cast<float>(std::clamp(double(resources.at(key))+delta,0.0,limit));
    resources.set(it->first,value);
    return {CharacterError::none,{value,it->second.vital&&value==0}};
}
}
