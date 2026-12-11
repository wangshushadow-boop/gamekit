#include "nautilus/systems/home_catalog.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace nautilus {
namespace {
void check_fields(const YAML::Node& node, std::initializer_list<const char*> keys) {
    if (!node.IsMap() || node.size() != keys.size()) throw std::runtime_error("家园配置字段数量非法");
    for (const auto* key : keys)
        if (!node[key]) throw std::runtime_error(std::string("家园配置缺少字段：") + key);
}
uint32_t count(const YAML::Node& node, const char* key, bool allow_zero = false) {
    const auto n = node[key].as<uint32_t>();
    if (!allow_zero && n == 0) throw std::runtime_error(std::string("家园数量必须为正：") + key);
    return n;
}
double positive(const YAML::Node& node, const char* key, double limit) {
    const double n = node[key].as<double>();
    if (!std::isfinite(n) || n <= 0 || n > limit) throw std::runtime_error(std::string("家园数值超限：") + key);
    return n;
}
std::string item_id(const YAML::Node& node, const char* key) {
    const auto id = node[key].as<std::string>();
    if (!id.starts_with("nautilus_") || id.size() >= 64 || id.size() == std::string_view("nautilus_").size() ||
        !std::all_of(id.begin(), id.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        })) throw std::runtime_error("非法家园物品标识：" + id);
    return id;
}
}

HomeCatalog load_home_catalog(const std::filesystem::path& path) {
    const auto docs=YAML::LoadAllFromFile(path.string());
    if(docs.size()!=1)throw std::runtime_error("家园目录必须为一个文档");
    const auto& root=docs.front();
    check_fields(root,{"schema_version","construction_tool","buildings","healing_item","healing_hp"});
    HomeCatalog catalog;
    catalog.construction_tool=item_id(root,"construction_tool");
    catalog.healing_item=item_id(root,"healing_item");
    catalog.healing_hp=positive(root,"healing_hp",1e6);
    const auto buildings=root["buildings"];
    if(root["schema_version"].as<int>()!=3||!buildings.IsSequence()||!buildings.size()||buildings.size()>128)
        throw std::runtime_error("家园目录版本或建筑数量非法");
    std::unordered_set<std::string> kits,recipes;
    std::unordered_set<uint32_t> kinds;
    for(const auto& row:buildings){
        check_fields(row,{"kind","name","kit_item","wood","stone","radius_m","max_level","upgrade_wood","upgrade_stone","warehouse","production"});
        BuildingDefinition def;
        def.kind=count(row,"kind");def.name=row["name"].as<std::string>();def.kit_item=item_id(row,"kit_item");
        def.wood=count(row,"wood",true);def.stone=count(row,"stone",true);def.radius_m=positive(row,"radius_m",32);
        def.max_level=count(row,"max_level");def.upgrade_wood=count(row,"upgrade_wood",true);def.upgrade_stone=count(row,"upgrade_stone",true);
        if(def.kind>INT32_MAX||!kinds.insert(def.kind).second||!kits.insert(def.kit_item).second||
           def.name.empty()||def.name.size()>=64||(!def.wood&&!def.stone)||def.max_level>10||
           (def.max_level>1&&!def.upgrade_wood&&!def.upgrade_stone)||def.upgrade_wood>100000||def.upgrade_stone>100000)
            throw std::runtime_error("建筑定义非法");
        if(!row["warehouse"].IsNull()){
            const auto node=row["warehouse"];check_fields(node,{"slots","weight_g"});
            WarehouseDefinition storage{count(node,"slots"),node["weight_g"].as<uint64_t>()};
            if(!storage.weight_g||storage.slots>4096/def.max_level||storage.weight_g>UINT64_MAX/def.max_level)
                throw std::runtime_error("仓储容量非法");
            def.warehouse=storage;
        }
        if(!row["production"].IsNull()){
            const auto node=row["production"];check_fields(node,{"queue_capacity","queue_slots_per_level","speed_per_level","recipe"});
            ProductionDefinition prod;
            prod.queue_capacity=count(node,"queue_capacity");prod.queue_slots_per_level=count(node,"queue_slots_per_level",true);
            prod.speed_per_level=node["speed_per_level"].as<double>();
            if(prod.queue_capacity>128||prod.queue_slots_per_level>128||prod.capacity(def.max_level)>128||
               !std::isfinite(prod.speed_per_level)||prod.speed_per_level<0||prod.speed_per_level>10)
                throw std::runtime_error("生产队列配置非法");
            const auto recipe=node["recipe"];check_fields(recipe,{"id","input_item","input_count","output_item","output_count","duration_s"});
            auto id=recipe["id"].as<std::string>();
            if(id.empty()||id.size()>=64||!std::all_of(id.begin(),id.end(),[](char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';})||
               !recipes.insert(id).second)throw std::runtime_error("配方标识非法或重复");
            prod.recipe={std::move(id),item_id(recipe,"input_item"),item_id(recipe,"output_item"),count(recipe,"input_count"),count(recipe,"output_count"),positive(recipe,"duration_s",31536000.)};
            def.production=std::move(prod);
        }
        if((def.warehouse&&def.production)||(def.capability()==FacilityCapability::none&&def.max_level!=1))
            throw std::runtime_error("建筑功能配置冲突");
        catalog.buildings.push_back(std::move(def));
    }
    std::sort(catalog.buildings.begin(),catalog.buildings.end(),[](const auto& a,const auto& b){return a.kind<b.kind;});
    // 当前初始家园预设及 HUD 引用长椅、小屋。
    if(!catalog.building(1)||!catalog.building(2))throw std::runtime_error("缺少初始家园套件");
    return catalog;
}
}
