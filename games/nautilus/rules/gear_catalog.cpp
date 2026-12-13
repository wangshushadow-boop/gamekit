#include "nautilus/rules/gear_catalog.hpp"
#include "nautilus/rules/config_document.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <stdexcept>
#include <utility>
namespace nautilus {
GearCatalog GearCatalog::load(const std::filesystem::path& root){
    return parse(load_section(root,"items.equipment"));
}
GearCatalog GearCatalog::parse(const YAML::Node& n){
    if(!n.IsMap()||n.size()!=3||!n["gear"].IsSequence()||!n["layout"].IsMap()||!n["definitions"].IsSequence())
        throw std::runtime_error("装备目录格式非法");
    GearCatalog out;
    const auto text=[](const YAML::Node& row,const char* key,bool empty=false){
        if(!row[key].IsScalar())throw std::runtime_error("装备目录字段必须为文本");
        auto v=row[key].as<std::string>();
        if((!empty&&v.empty())||v.size()>=64)throw std::runtime_error("装备目录字段长度非法");
        return v;
    };
    for(const auto& row:n["gear"]){
        if(!row.IsMap()||row.size()!=6)throw std::runtime_error("装备目录字段非法");
        GearDefinition d{text(row,"definition_id"),
            text(row,"visual"),text(row,"icon"),text(row,"blade",true),row["starter"].as<bool>(),row["starter_equip"].as<bool>()};
        if(!out.indices_.emplace(d.definition_id,static_cast<int>(out.rows_.size())).second||
           !std::all_of(d.icon.begin(),d.icon.end(),[](unsigned char ch){return (ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-';})||
           (d.starter_equip&&!d.starter))throw std::runtime_error("装备目录重复或非法："+d.definition_id);
        out.rows_.push_back(std::move(d));
    }
    if(out.rows_.empty()||out.rows_.size()>100000)throw std::runtime_error("装备目录数量非法");
    return out;
}
int GearCatalog::index(std::string_view definition)const noexcept{
    const auto it=indices_.find(definition);
    return it==indices_.end()?-1:it->second;
}
}
