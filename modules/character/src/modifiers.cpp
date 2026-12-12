#include "rules.hpp"
#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace gamekit::character::detail {
namespace {
auto key(const Modifier& m){return std::tie(m.source_id,m.attribute,m.operation);}

bool valid(const Modifier& m){
    return valid_identifier(m.source_id)&&std::isfinite(m.value)&&
           (m.operation==ModifierOperation::add||(m.operation==ModifierOperation::multiply&&m.value>=0));
}
}

void upsert(std::vector<Modifier>& modifiers,Modifier modifier){
    const auto it=std::find_if(modifiers.begin(),modifiers.end(),[&](const auto& m){return key(m)==key(modifier);});
    if(it==modifiers.end())modifiers.push_back(std::move(modifier));
    else *it=std::move(modifier);
}

bool replace_source(std::vector<Modifier>& modifiers,std::string_view source,std::span<const Modifier> values){
    if(!valid_identifier(source))return false;
    for(const auto& m:values)if(m.source_id!=source)return false;
    std::erase_if(modifiers,[&](const auto& m){return m.source_id==source;});
    if(!values.empty())modifiers.insert(modifiers.end(),values.begin(),values.end());
    return true;
}

bool apply_modifiers(std::vector<Modifier>& mods,const Attributes& base,Attributes& effective){
    // 按来源确定计算顺序，同一来源、属性和运算的组合只能出现一次。
    std::sort(mods.begin(),mods.end(),[](const auto& a,const auto& b){return key(a)<key(b);});
    for(std::size_t i=0;i<mods.size();++i){
        if(!valid(mods[i])||!base.contains(mods[i].attribute)||(i&&key(mods[i-1])==key(mods[i])))return false;
    }
    effective=base;
    if(mods.empty())return true;
    for(const auto& [name,value]:base.entries()){
        double sum=value,product=1;
        for(const auto& m:mods)if(m.attribute==name){
            if(m.operation==ModifierOperation::add)sum+=m.value;
            else product*=m.value;
        }
        const double result=sum*product;
        if(!representable(result))return false;
        if(result!=value)effective.set(name,static_cast<float>(std::max(0.0,result)));
    }
    return true;
}
}
