#include "nautilus/rules/config_document.hpp"
#include "definition_catalog.hpp"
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
        keys(doc,name,{"schema_version","environment","growth","universe","types","terrain","weather","ecosystems","spawns"});
    }else if(name=="battle"){
        keys(doc,name,{"schema_version","action","ability","combat","status_effect"});
        keys(doc["action"],"action",{"policies"});
        keys(doc["ability"],"ability",{"actions","movesets","innate"});
        keys(doc["combat"],"combat",{"tuning","geometry","melee","projectile","weapons"});
    }else if(name=="items"){
        keys(doc,name,{"schema_version","inventory","equipment"});
        keys(doc["inventory"],"inventory",{"defaults","roles","consumable","definitions"});
        keys(doc["equipment"],"equipment",{"layout","definitions","gear"});
    }else if(name=="runtime"){
        keys(doc,name,{"schema_version","actor","spawn","simulation","significance","interest"});
        keys(doc["spawn"],"spawn",{"rest"});
    }else if(name=="progression"){
        keys(doc,name,{"schema_version","player_definition_id","character","behaviors"});
    }else if(name=="trade"){
        keys(doc,name,{"schema_version","economy"});
        keys(doc["economy"],"economy",{"shop","defaults"});
    }else if(name=="behavior")keys(doc,name,{"schema_version","ai","interaction"});
    else if(name=="motion")keys(doc,name,{"schema_version","movement","physics","spatial"});
    else if(name=="activities")keys(doc,name,{"schema_version","instance","quests","loot"});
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

// 文件名是对外调参名称，目标路径是各业务解析器消费的类型化集合。
// 目录白名单同时限制服务端可替换的文件，避免从网络路径任意读写。
struct Binding {
    std::string_view file,category,target;
    std::string path()const{return "config/definitions/"+std::string(file)+".yaml";}
    std::string_view name()const{return file.substr(file.rfind('/')+1);}
};
constexpr Binding bindings[]={
    {"actors/players","progression","character"},
    {"actors/monsters","progression","character"},
    {"actors/npcs","progression","character"},
    {"actors/bosses","progression","character"},
    {"behaviors/profiles","progression","behaviors"},
    {"items/inventory","items","inventory.definitions"},
    {"items/equipment","items","equipment.definitions"},
    {"items/gear","items","equipment.gear"},
    {"abilities/weapons","battle","combat.weapons"},
    {"abilities/actions","battle","ability.actions"},
    {"abilities/movesets","battle","ability.movesets"},
    {"abilities/innate","battle","ability.innate"},
    {"planets/types","world","types"},
    {"planets/terrain","world","terrain"},
    {"planets/climates","world","weather"},
    {"planets/ecosystems","world","ecosystems"},
    {"spawns/spawns","world","spawns"},
    {"buildings/buildings","industry","construction.buildings"},
    {"recipes/recipes","industry","construction.recipes"},
    {"quests/quests","activities","quests"},
    {"loot/loot","activities","loot"},
};
std::string rule_path(std::string_view category){return "config/"+std::string(category)+".yaml";}

void validate_source(std::string_view path,const YAML::Node& doc){
    if(!doc.IsMap()||doc["schema_version"].as<unsigned>()!=1)
        throw std::invalid_argument(std::string(path)+" 配置版本无效");
    validate_tree(doc);
    if(path.starts_with("config/definitions/")){
        keys(doc,path,{"schema_version","definitions"});
        if(!doc["definitions"].IsSequence())throw std::invalid_argument(std::string(path)+" 定义必须为列表");
    }
}

YAML::Node read_source(const std::filesystem::path& root,const std::string& path){
    auto docs=YAML::LoadAllFromFile((root/path).string());
    if(docs.size()!=1)throw std::runtime_error(path+" 仅允许一份 YAML 文档");
    validate_source(path,docs.front());
    return docs.front();
}

YAML::Node assemble(const DocumentMap& sources,std::string_view category){
    std::map<std::string_view,YAML::Node> collections;
    for(const auto& binding:bindings)if(binding.category==category){
        auto& rows=collections.try_emplace(binding.target,YAML::NodeType::Sequence).first->second;
        for(const auto& row:sources.at(binding.path())["definitions"])rows.push_back(row);
    }
    const auto& rules=sources.at(rule_path(category));
    auto doc=collections.empty()?rules:YAML::Clone(rules);
    for(const auto& [target,rows]:collections){
        const auto dot=target.find('.');
        auto group=doc;
        if(dot!=target.npos){
            const std::string parent(target.substr(0,dot));
            if(!doc[parent])doc[parent]=YAML::Node(YAML::NodeType::Map);
            if(!doc[parent].IsMap())throw std::invalid_argument(parent+" 需要映射");
            group.reset(doc[parent]);
        }
        const std::string key(target.substr(dot==target.npos?0:dot+1));
        if(group[key])throw std::invalid_argument(std::string(target)+" 已由定义目录提供，禁止重复配置");
        group[key]=resolve_definitions(rows,target);
    }
    validate_document(category,doc);
    return doc;
}

void read_category(ConfigDocuments& documents,const std::filesystem::path& root,std::string_view category){
    const auto path=rule_path(category);
    config_category(path);
    documents.sources.emplace(path,read_source(root,path));
    for(const auto& binding:bindings)if(binding.category==category)
        documents.sources.emplace(binding.path(),read_source(root,binding.path()));
    documents.rules.emplace(category,assemble(documents.sources,category));
}

// 未被当前家园选中的出生组也要检查，避免前往另一种星球时才发现悬空引用。
void validate_spawns(const DocumentMap& rules){
    std::set<std::string> actors,gear;
    for(const auto& row:rules.at("progression")["character"])
        if(row["role"].as<std::string>()!="player")actors.insert(row["id"].Scalar());
    for(const auto& row:rules.at("items")["equipment"]["gear"])gear.insert(row["id"].Scalar());
    for(const auto& group:rules.at("world")["spawns"]){
        const auto id=group["id"].Scalar();
        const auto rows=group["actors"];
        if(!rows.IsSequence())throw std::invalid_argument("出生组缺少角色列表 "+id);
        for(const auto& row:rows){
            if(!actors.contains(row["definition_id"].as<std::string>()))
                throw std::invalid_argument("出生组引用无效角色 "+id);
            for(const auto key:{"gear","spares"})if(const auto list=row[key]){
                if(!list.IsSequence())throw std::invalid_argument("出生装备必须为列表 "+id);
                for(const auto& item:list)if(!gear.contains(item.as<std::string>()))
                    throw std::invalid_argument("出生组引用无效装备 "+id);
            }
        }
    }
}

// 存档、在途动作和客户端按这些标识关联。更换集合结构须重建会话。
void check_layout(const YAML::Node& before,const YAML::Node& after){
    if(before.size()!=after.size())throw std::invalid_argument("增删模板需要重启会话");
    for(size_t i=0;i<before.size();++i){
        if(!after[i].IsMap()||!after[i]["id"].IsScalar()||before[i]["id"].Scalar()!=after[i]["id"].Scalar()||
           !equal_node(before[i]["abstract"],after[i]["abstract"]))
            throw std::invalid_argument("修改模板标识、次序或抽象性需要重启会话");
    }
}

std::string replace_source(ConfigDocuments& docs,const std::string& path,const YAML::Node& source){
    const auto category=config_category(path);
    validate_source(path,source);
    auto& previous=docs.sources.at(path);
    if(path.starts_with("config/definitions/"))check_layout(previous["definitions"],source["definitions"]);
    const auto original=previous;
    previous.reset(source);
    try{
        auto rules=docs.rules;
        rules.at(category).reset(assemble(docs.sources,category));
        if(category=="world"||category=="progression"||category=="items")validate_spawns(rules);
        docs.rules.swap(rules);
    }catch(...){previous.reset(original);throw;}
    return category;
}

// 给子模板设置继承字段时只补齐本次路径，避免把其余父模板参数固化到子模板。
void override_field(YAML::Node source,const YAML::Node& resolved,std::string_view path,const YAML::Node& value){
    const auto end=path.find_first_of(".[");
    const std::string key(path.substr(0,end));
    if(key.empty()||!resolved.IsMap()||!resolved[key])throw std::invalid_argument("未找到定义字段 "+key);
    if(end==path.npos){
        if(value.Type()!=resolved[key].Type())throw std::invalid_argument("配置节点类型无效");
        source[key]=value;
    }else if(path[end]=='.'){
        override_field(source[key],resolved[key],path.substr(end+1),value);
    }else{
        // 序列始终整体继承或整体覆盖。
        if(!source[key])source[key]=YAML::Clone(resolved[key]);
        auto field=section(source,path);
        if(field.Type()!=value.Type())throw std::invalid_argument("配置节点类型无效");
        field=value;
    }
}
}

std::string ConfigDocuments::reload(const std::filesystem::path& root,std::string_view path){
    config_category(path);
    return replace_source(*this,std::string(path),read_source(root,std::string(path)));
}

std::string ConfigDocuments::update(std::string_view key,std::string_view yaml){
    const auto dot=key.find('.');
    if(dot==key.npos||dot+1==key.size())throw std::invalid_argument("需要大类和配置节点名");
    const auto values=YAML::LoadAll(std::string(yaml));
    if(values.size()!=1)throw std::invalid_argument("需要单个配置值");
    const auto& value=values.front();
    validate_tree(value);
    const auto tail=key.substr(dot+1);
    if(key.substr(0,dot)!="definitions"){
        const auto path=rule_path(key.substr(0,dot));
        if(!rules.contains(key.substr(0,dot)))throw std::invalid_argument("未知配置大类");
        auto source=YAML::Clone(sources.at(path));
        auto field=section(source,tail);
        if(field.Type()!=value.Type())throw std::invalid_argument("配置节点类型无效");
        field=value;
        return replace_source(*this,path,source);
    }
    const auto open=tail.find('[');
    const auto name=tail.substr(0,open);
    for(const auto& binding:bindings)if(binding.name()==name){
        const auto path=binding.path();
        auto source=YAML::Clone(sources.at(path));
        if(open==tail.npos){
            source["definitions"]=value;
            return replace_source(*this,path,source);
        }
        const auto close=tail.find(']',open);
        if(close==tail.npos||tail.substr(close+1,1)!=".")throw std::invalid_argument("需要定义 ID 和字段名");
        const auto id=tail.substr(open+1,close-open-1);
        const auto field=tail.substr(close+2);
        for(auto row:source["definitions"])if(row["id"].Scalar()==id){
            YAML::Node resolved=row;
            if(!row["abstract"].as<bool>(false)){
                for(const auto& entry:section(rules.at(std::string(binding.category)),binding.target))
                    if(entry["id"].Scalar()==id){resolved.reset(entry);break;}
            }
            override_field(row,resolved,field,value);
            return replace_source(*this,path,source);
        }
        throw std::invalid_argument("未找到模板 "+std::string(id));
    }
    throw std::invalid_argument("未知定义集合 "+std::string(name));
}

ConfigScope::ConfigScope(const std::filesystem::path& root,const ConfigDocuments& documents)
    :root_(root),documents_(documents),previous_(current){current=this;}
ConfigScope::~ConfigScope(){current=previous_;}

std::string config_category(std::string_view path){
    for(auto name:categories)if(path==rule_path(name))return std::string(name);
    for(const auto& binding:bindings)if(path==binding.path())return std::string(binding.category);
    throw std::invalid_argument("未知业务配置："+std::string(path));
}
YAML::Node load_document(const std::filesystem::path& root,std::string_view category){
    if(current&&current->root_==root)return current->documents_.rules.at(std::string(category));
    ConfigDocuments docs;
    read_category(docs,root,category);
    return docs.rules.at(std::string(category));
}

ConfigDocuments load_documents(const std::filesystem::path& root){
    if(current&&current->root_==root)return current->documents();
    ConfigDocuments result;
    for(auto name:categories)read_category(result,root,name);
    validate_spawns(result.rules);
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
