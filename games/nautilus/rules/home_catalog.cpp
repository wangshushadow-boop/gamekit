#include "nautilus/rules/home_catalog.hpp"
#include "nautilus/rules/config_document.hpp"
#include "gamekit/production/yaml.hpp"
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
void validate_item(const std::string& id) {
    if (!id.starts_with("nautilus_") || id.size() >= 64 || id.size() == std::string_view("nautilus_").size() ||
        !std::all_of(id.begin(), id.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        })) throw std::runtime_error("非法家园物品标识：" + id);
}
}

IndustryConfig load_industry_config(const std::filesystem::path& data) {
    const auto document=load_document(data,"industry");
    check_fields(document,{"schema_version","construction","production"});
    const auto root=document["construction"];
    const auto production=document["production"];
    check_fields(root,{"construction_tool","buildings"});
    check_fields(production,{"speed"});
    IndustryConfig config;
    config.production.speed=positive(production,"speed",1000);
    if(config.production.speed<0.01)throw std::runtime_error("生产速度倍率不能低于 0.01");
    auto& catalog=config.construction;
    catalog.construction_tool=root["construction_tool"].as<std::string>();
    validate_item(catalog.construction_tool);
    const auto buildings=root["buildings"];
    if(!buildings.IsSequence()||!buildings.size()||buildings.size()>128)
        throw std::runtime_error("家园建筑数量非法");
    std::unordered_set<std::string> kits,recipes;
    std::unordered_set<uint32_t> kinds;
    auto read_recipe=[&](const YAML::Node& node){
        auto recipe=gamekit::production::parse_recipe(node);
        const auto& id=recipe.id;
        if(id.size()>=64||!std::all_of(id.begin(),id.end(),[](char c){
            return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';
        })||!recipes.insert(id).second)throw std::runtime_error("配方标识非法或重复");
        for(const auto& input:recipe.inputs)validate_item(input.item);
        for(const auto& output:recipe.outputs)validate_item(output.item);
        return recipe;
    };
    for(const auto& row:buildings){
        check_fields(row,{"kind","name","kit_recipe","radius_m","max_level","upgrade_wood","upgrade_stone","warehouse","production"});
        BuildingDefinition def;
        def.kind=count(row,"kind");def.name=row["name"].as<std::string>();
        def.kit_recipe=read_recipe(row["kit_recipe"]);
        // 家园建造界面展示木材、石料和一个套件，其他游戏可使用任意材料。
        if(def.kit_recipe.duration_ms||def.kit_recipe.outputs.size()!=1||def.kit_recipe.outputs.front().quantity!=1)
            throw std::runtime_error("套件必须即时产出一件");
        for(const auto& input:def.kit_recipe.inputs)
            if(input.item!="nautilus_wood"&&input.item!="nautilus_stone")throw std::runtime_error("套件材料非法");
        def.radius_m=positive(row,"radius_m",32);
        def.max_level=count(row,"max_level");def.upgrade_wood=count(row,"upgrade_wood",true);def.upgrade_stone=count(row,"upgrade_stone",true);
        if(def.kind>INT32_MAX||!kinds.insert(def.kind).second||!kits.insert(def.kit_item()).second||
           def.name.empty()||def.name.size()>=64||def.max_level>10||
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
            prod.recipe=read_recipe(node["recipe"]);
            // 当前设施的交互与存档各展示一种投入和产出。
            if(prod.recipe.inputs.size()!=1||prod.recipe.outputs.size()!=1||
               !prod.recipe.duration_ms||prod.recipe.duration_ms>31536000000ULL)
                throw std::runtime_error("设施配方或生产时长非法");
            def.production=std::move(prod);
        }
        if((def.warehouse&&def.production)||(def.capability()==FacilityCapability::none&&def.max_level!=1))
            throw std::runtime_error("建筑功能配置冲突");
        catalog.buildings.push_back(std::move(def));
    }
    std::sort(catalog.buildings.begin(),catalog.buildings.end(),[](const auto& a,const auto& b){return a.kind<b.kind;});
    // 当前初始家园预设及 HUD 引用长椅、小屋。
    if(!catalog.building(1)||!catalog.building(2))throw std::runtime_error("缺少初始家园套件");
    return config;
}

void HomeCatalog::validate_update(const HomeCatalog& next)const {
    if(construction_tool!=next.construction_tool||buildings.size()!=next.buildings.size())
        throw std::runtime_error("更换建造工具或增删建筑类型需要重建会话");
    // 已生成的占地、物品注册和容器依赖这些字段。成本、产量和耗时仅影响之后的操作。
    for(const auto& current:buildings){
        const auto* def=next.building(current.kind);
        if(!def||current.radius_m!=def->radius_m||current.max_level!=def->max_level||
           current.warehouse!=def->warehouse||current.capability()!=def->capability()||
           current.kit_recipe.id!=def->kit_recipe.id||current.kit_item()!=def->kit_item())
            throw std::runtime_error("更改建筑占地、等级、套件或设施结构需要重建会话");
        if(!current.production)continue;
        const auto& a=*current.production;
        const auto& b=*def->production;
        if(a.queue_capacity!=b.queue_capacity||a.queue_slots_per_level!=b.queue_slots_per_level||
           a.recipe.id!=b.recipe.id||a.recipe.inputs.front().item!=b.recipe.inputs.front().item||
           a.recipe.outputs.front().item!=b.recipe.outputs.front().item)
            throw std::runtime_error("更改生产队列容量、配方标识或物品类型需要重建会话");
    }
}
}
