#include "nautilus/rules/config_document.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace nautilus {
namespace {
thread_local const ConfigScope* current=nullptr;
using namespace std::literals;
constexpr std::string_view categories[]={"runtime"sv,"motion"sv,"behavior"sv,"battle"sv,"progression"sv,
    "world"sv,"industry"sv,"items"sv,"trade"sv,"activities"sv,"community"sv};
void validate_tree(const YAML::Node& node,unsigned depth=0){
    if(depth>32)throw std::runtime_error("配置层级过深");
    if(node.IsMap()){
        std::set<std::string> names;
        for(const auto& entry:node){
            const auto name=entry.first.as<std::string>();
            if(name.empty()||!names.insert(name).second)throw std::runtime_error("配置字段为空或重复："+name);
            validate_tree(entry.second,depth+1);
        }
    }else if(node.IsSequence())for(const auto& row:node)validate_tree(row,depth+1);
}
// 明确业务文档的分组边界。子模块内部字段由各自的解析器继续严格校验。
void keys(const YAML::Node& node,std::string_view path,std::initializer_list<const char*> expected){
    if(!node.IsMap()||node.size()!=expected.size())throw std::invalid_argument(std::string(path)+" 字段缺失或多余");
    for(auto key:expected)if(!node[key])throw std::invalid_argument(std::string(path)+" 缺少 "+key);
}
void validate_document(std::string_view name,const YAML::Node& doc){
    if(!doc.IsMap()||doc["schema_version"].as<unsigned>()!=1)
        throw std::invalid_argument(std::string(name)+" 配置版本无效");
    validate_tree(doc);
    if(name=="world"){
        keys(doc,name,{"schema_version","environment","growth","universe","terrain","weather"});
        for(auto group:{"terrain","weather"})keys(doc[group],group,{"forest","ocean","desert","snow"});
    }else if(name=="battle"){
        keys(doc,name,{"schema_version","action","ability","combat","status_effect"});
        keys(doc["action"],"action",{"policies"});
        keys(doc["ability"],"ability",{"actions","movesets","innate"});
        keys(doc["combat"],"combat",{"tuning","geometry","melee","projectile","weapons"});
    }else if(name=="items"){
        keys(doc,name,{"schema_version","inventory","equipment"});
        keys(doc["inventory"],"inventory",{"defaults","consumable","definitions"});
        keys(doc["equipment"],"equipment",{"layout","definitions","gear"});
    }else if(name=="runtime"){
        keys(doc,name,{"schema_version","actor","spawn","simulation","significance","interest"});
        keys(doc["spawn"],"spawn",{"actors","population"});
    }else if(name=="progression"){
        keys(doc,name,{"schema_version","character"});
        keys(doc["character"],"character",{"player","beast","rabbit"});
    }else if(name=="trade"){
        keys(doc,name,{"schema_version","economy"});
        keys(doc["economy"],"economy",{"shop","defaults"});
    }else if(name=="behavior")keys(doc,name,{"schema_version","ai","interaction"});
    else if(name=="motion")keys(doc,name,{"schema_version","movement","physics","spatial"});
    else if(name=="activities")keys(doc,name,{"schema_version","instance"});
    else if(name=="community")keys(doc,name,{"schema_version","territory","organization"});
    else if(name=="industry")keys(doc,name,{"schema_version","construction","production"});
}
bool equal_node(const YAML::Node& a,const YAML::Node& b){
    if(!a||!b)return !a&&!b;
    if(a.Type()!=b.Type()||a.size()!=b.size())return false;
    if(a.IsScalar())return a.Scalar()==b.Scalar()&&a.Tag()==b.Tag();
    if(a.IsMap())for(const auto& row:a){
        if(!equal_node(row.second,b[row.first.as<std::string>()]))return false;
    }
    if(a.IsSequence())for(size_t i=0;i<a.size();++i)if(!equal_node(a[i],b[i]))return false;
    return true;
}
}

YAML::Node updated_document(const YAML::Node& original,std::string_view key,std::string_view yaml){
    const auto dot=key.find('.');
    if(dot==key.npos||dot+1==key.size())throw std::invalid_argument("需要大类和配置节点名");
    auto candidate=YAML::Clone(original);
    auto target=section(candidate,key.substr(dot+1));
    const auto docs=YAML::LoadAll(std::string(yaml));
    if(docs.size()!=1||docs.front().Type()!=target.Type())throw std::invalid_argument("配置节点类型无效");
    target=docs.front();
    validate_document(key.substr(0,dot),candidate);
    return candidate;
}

ConfigScope::ConfigScope(const std::filesystem::path& root,const ConfigDocuments& documents)
    :root_(root),documents_(documents),previous_(current){current=this;}
ConfigScope::~ConfigScope(){current=previous_;}

std::string config_category(std::string_view path){
    for(auto name:categories)if(path=="config/"+std::string(name)+".yaml")return std::string(name);
    throw std::invalid_argument("未知业务配置："+std::string(path));
}
YAML::Node load_document(const std::filesystem::path& root,std::string_view category){
    if(current&&current->root_==root){
        auto it=current->documents_.find(category);
        if(it!=current->documents_.end())return it->second;
    }
    const auto path="config/"+std::string(category)+".yaml";
    config_category(path);
    auto docs=YAML::LoadAllFromFile((root/path).string());
    if(docs.size()!=1)
        throw std::runtime_error(path+" 格式或版本无效");
    validate_document(category,docs.front());
    return docs.front();
}
ConfigDocuments load_documents(const std::filesystem::path& root){
    ConfigDocuments result;
    for(auto name:categories)result.emplace(name,load_document(root,name));
    return result;
}
YAML::Node section(const YAML::Node& document,std::string_view key){
    if(key.empty())return document;
    const auto end=key.find_first_of(".[");
    if(!end||!document.IsMap())throw std::invalid_argument("无效的配置路径："+std::string(key));
    auto next=document[std::string(key.substr(0,end))];
    if(!next)throw std::invalid_argument("缺少配置节点："+std::string(key));
    if(end==key.npos)return next;
    auto tail=key.substr(end);
    if(tail.front()=='['){
        const auto close=tail.find(']');
        if(!next.IsSequence()||close==tail.npos||close<2)throw std::invalid_argument("无效的配置列表选择器");
        const auto selector=tail.substr(1,close-1);
        YAML::Node selected(YAML::NodeType::Undefined);
        // 面板按当前列表位置定位，业务调用方可使用稳定定义 ID，含点号的 ID 也可直接使用。
        if(selector.find_first_not_of("0123456789")==selector.npos){
            const auto index=std::stoull(std::string(selector));
            if(index<next.size())selected.reset(next[index]);
        }else for(const auto& row:next){
            if(!row.IsMap())continue;
            for(auto id:{"id","item_id","definition_id","item_definition_id"}){
                if(!row[id])continue;
                if(row[id].Scalar()==selector){
                    if(selected)throw std::invalid_argument("定义 ID 不唯一");
                    selected.reset(row);
                }
                break;
            }
        }
        if(!selected)throw std::invalid_argument("未找到配置条目："+std::string(selector));
        next.reset(selected);
        tail.remove_prefix(close+1);
    }
    if(tail.empty())return next;
    if(tail.front()!='.'||tail.size()==1)throw std::invalid_argument("无效的配置路径");
    return section(next,tail.substr(1));
}
YAML::Node load_section(const std::filesystem::path& root,std::string_view key){
    const auto dot=key.find('.');
    return section(load_document(root,key.substr(0,dot)),dot==key.npos?std::string_view{}:key.substr(dot+1));
}
bool ConfigChange::changed(std::string_view key)const{
    const auto dot=key.find('.');
    if(key.substr(0,dot)!=category)return false;
    if(dot==key.npos)return !equal_node(before,after);
    return !equal_node(section(before,key.substr(dot+1)),section(after,key.substr(dot+1)));
}
}
