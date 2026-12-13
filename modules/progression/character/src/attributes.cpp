#include "rules.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace gamekit::character {
float Attributes::at(std::string_view key) const {
    const auto it=entries().find(key);
    if(it==entries().end())throw std::out_of_range("未知数值键");
    return it->second;
}

void Attributes::set(const std::string& key,float value){
    if(data_.use_count()!=1)data_=std::make_shared<Table>(*data_);
    data_->insert_or_assign(key,value);
}

namespace detail {
bool valid_identifier(std::string_view id){
    return !id.empty()&&std::all_of(id.begin(),id.end(),[](char c){
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
               c=='_'||c=='.'||c=='-';
    });
}

bool representable(double value){
    return std::isfinite(value)&&std::abs(value)<=std::numeric_limits<float>::max();
}

bool grow(const CharacterDefinition& d,std::uint32_t level,Attributes& base){
    if(!level)return false;
    base=d.attributes;
    if(level==1)return true;
    for(const auto& [name,rate]:d.growth.entries()){
        const double value=d.attributes.at(name)+double(rate)*(level-1);
        if(!representable(value)||value<0)return false;
        base.set(name,static_cast<float>(value));
    }
    return true;
}
}

bool valid_definition(const CharacterDefinition& d){
    if(d.schema_version!=1||!detail::valid_identifier(d.id)||d.name.empty()||
       !detail::valid_identifier(d.faction)||d.attributes.entries().empty())return false;
    for(const auto& [key,value]:d.attributes.entries())
        if(!detail::valid_identifier(key)||!std::isfinite(value)||value<0)return false;
    for(const auto& [key,value]:d.growth.entries())
        if(!d.attributes.contains(key)||!std::isfinite(value))return false;
    for(const auto& [key,rule]:d.resources)
        if(!detail::valid_identifier(key)||!d.attributes.contains(rule.capacity)||
           (rule.vital&&d.attributes.at(rule.capacity)<1))return false;
    return true;
}
}
