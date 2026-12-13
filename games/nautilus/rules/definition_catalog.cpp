#include "definition_catalog.hpp"
#include <map>
#include <stdexcept>
#include <string>

namespace nautilus {
namespace {
std::string identifier(const YAML::Node& node){
    if(!node.IsScalar()||node.Scalar().empty()||node.Scalar().size()>128||
       node.Scalar().find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos)
        throw std::invalid_argument("定义 ID 必须是非空英文标识或数字");
    return node.Scalar();
}

// 只合并映射。序列中的次序可能表达动作衔接、材料或槽位顺序，整体替换。
void overlay(YAML::Node target,const YAML::Node& source,bool top){
    for(const auto& pair:source){
        const auto key=pair.first.as<std::string>();
        if(top&&(key=="extends"||key=="abstract"))continue;
        const auto field=pair.second;
        if(field.IsMap()&&target[key].IsMap())overlay(target[key],field,false);
        else target[key]=YAML::Clone(field);
    }
}

struct Entry {
    YAML::Node source;
    YAML::Node value{YAML::NodeType::Undefined};
    bool visiting=false;
    bool abstract=false;
    unsigned ancestors=0;
};

class Resolver {
    std::map<std::string,Entry> entries_;
    const YAML::Node& expand(const std::string& id,unsigned depth){
        auto pos=entries_.find(id);
        if(pos==entries_.end())throw std::invalid_argument("找不到父模板 "+id);
        auto& entry=pos->second;
        if(entry.visiting)throw std::invalid_argument("模板循环继承 "+id);
        if(entry.value)return entry.value;
        if(depth>32)throw std::invalid_argument("模板继承层级过深 "+id);
        entry.visiting=true;
        const auto& source=entry.source;
        auto value=YAML::Node(YAML::NodeType::Map);
        if(auto parent=source["extends"]){
            const auto parent_id=identifier(parent);
            const auto& inherited=expand(parent_id,depth+1);
            // 缓存父模板不能使层级限制依赖于 YAML 的声明顺序。
            entry.ancestors=entries_.at(parent_id).ancestors+1;
            if(entry.ancestors>32)throw std::invalid_argument("模板继承层级过深 "+id);
            value=YAML::Clone(inherited);
        }
        overlay(value,source,true);
        entry.value.reset(value);
        entry.visiting=false;
        return entry.value;
    }
public:
    YAML::Node resolve(const YAML::Node& rows){
        for(const auto& row:rows){
            if(!row.IsMap())throw std::invalid_argument("对象定义必须为映射");
            const auto id=identifier(row["id"]);
            auto [it,inserted]=entries_.try_emplace(id);
            if(!inserted)throw std::invalid_argument("重复定义 "+id);
            it->second.source.reset(row);
            if(auto flag=row["abstract"])it->second.abstract=flag.as<bool>();
        }
        YAML::Node result(YAML::NodeType::Sequence);
        for(const auto& row:rows){
            const auto id=row["id"].Scalar();
            const auto& value=expand(id,0);
            if(!entries_.at(id).abstract)result.push_back(value);
        }
        return result;
    }
};
}

YAML::Node resolve_definitions(const YAML::Node& rows,std::string_view collection){
    try{return Resolver{}.resolve(rows);}
    catch(const std::exception& e){throw std::invalid_argument(std::string(collection)+" 加载失败，"+e.what());}
}
}
