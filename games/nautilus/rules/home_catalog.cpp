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
std::string recipe_reference(const HomeCatalog& catalog,const YAML::Node& node){
    if(!node.IsScalar())throw std::runtime_error("建筑配方必须引用配方 ID");
    const auto& id=node.Scalar();
    if(!catalog.recipes.contains(id))throw std::runtime_error("建筑引用未知配方："+id);
    return id;
}
}

IndustryConfig load_industry_config(const std::filesystem::path& data) {
    const auto document=load_document(data,"industry");
    check_fields(document,{"schema_version","construction","production"});
    const auto root=document["construction"];
    const auto production=document["production"];
    check_fields(root,{"construction_tool","buildings","recipes"});
    check_fields(production,{"speed"});
    IndustryConfig config;
    config.production.speed=positive(production,"speed",1000);
    if(config.production.speed<0.01)throw std::runtime_error("生产速度倍率不能低于 0.01");
    auto& catalog=config.construction;
    catalog.construction_tool=root["construction_tool"].as<std::string>();
    const auto recipes=root["recipes"];
    if(!recipes.IsSequence()||!recipes.size()||recipes.size()>4096)
        throw std::runtime_error("配方目录数量非法");
    for(const auto& node:recipes){
        auto recipe=gamekit::production::parse_recipe(node);
        if(recipe.id.size()>=64||recipe.duration_ms>31536000000ULL)
            throw std::runtime_error("配方标识或时长超限："+recipe.id);
        if(!catalog.recipes.try_emplace(recipe.id,std::move(recipe)).second)
            throw std::runtime_error("配方标识重复");
    }
    const auto buildings=root["buildings"];
    if(!buildings.IsSequence()||!buildings.size()||buildings.size()>1024)
        throw std::runtime_error("家园建筑数量非法");
    std::unordered_set<uint32_t> kinds;
    for(const auto& row:buildings){
        check_fields(row,{"id","name","kit_recipe","housing","planetary_engine","power_output","radius_m","max_level","upgrade_wood","upgrade_stone","warehouse","production"});
        BuildingDefinition def;
        def.id=count(row,"id");def.name=row["name"].as<std::string>();
        def.housing=row["housing"].as<bool>();
        def.planetary_engine=row["planetary_engine"].as<bool>();
        def.power_output=row["power_output"].as<int64_t>();
        if(def.power_output<0)throw std::runtime_error("每期发电量不能为负");
        def.kit_recipe=recipe_reference(catalog,row["kit_recipe"]);
        const auto& kit=catalog.recipes.at(def.kit_recipe);
        if(kit.duration_ms||kit.outputs.size()!=1||kit.outputs.front().quantity!=1)
            throw std::runtime_error("套件必须即时产出一件");
        def.radius_m=positive(row,"radius_m",32);
        def.max_level=count(row,"max_level");def.upgrade_wood=count(row,"upgrade_wood",true);def.upgrade_stone=count(row,"upgrade_stone",true);
        if(def.id>INT32_MAX||std::to_string(def.id)!=row["id"].Scalar()||!kinds.insert(def.id).second||
           !row["name"].IsScalar()||def.name.empty()||def.name.size()>=64||def.max_level>10||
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
            prod.recipe=recipe_reference(catalog,node["recipe"]);
            const auto& recipe=catalog.recipes.at(prod.recipe);
            // 当前设施的交互与存档各展示一种投入和产出。
            if(recipe.inputs.size()!=1||recipe.outputs.size()!=1||!recipe.duration_ms)
                throw std::runtime_error("设施配方或生产时长非法");
            def.production=std::move(prod);
        }
        const auto roles=def.housing+def.planetary_engine+(def.power_output>0)+
                         def.warehouse.has_value()+def.production.has_value();
        if(roles>1||(def.capability()==FacilityCapability::none&&def.max_level!=1))
            throw std::runtime_error("建筑功能配置冲突");
        catalog.buildings.push_back(std::move(def));
    }
    std::ranges::sort(catalog.buildings,{},&BuildingDefinition::id);
    return config;
}

void HomeCatalog::validate_update(const HomeCatalog& next)const {
    if(construction_tool!=next.construction_tool||buildings.size()!=next.buildings.size())
        throw std::runtime_error("更换建造工具或增删建筑类型需要重建会话");
    // 已生成的占地、物品注册和容器依赖这些字段。成本、产量和耗时仅影响之后的操作。
    for(const auto& current:buildings){
        const auto* def=next.building(current.id);
        if(!def||current.radius_m!=def->radius_m||current.max_level!=def->max_level||
           current.housing!=def->housing||current.planetary_engine!=def->planetary_engine||
           (current.power_output>0)!=(def->power_output>0)||
           current.warehouse!=def->warehouse||current.capability()!=def->capability()||
           current.kit_recipe!=def->kit_recipe||kit_item(current)!=next.kit_item(*def))
            throw std::runtime_error("更改建筑占地、等级、套件或设施结构需要重建会话");
        if(!current.production)continue;
        const auto& a=*current.production;
        const auto& b=*def->production;
        const auto& old_recipe=recipes.at(a.recipe);
        const auto& new_recipe=next.recipes.at(b.recipe);
        if(a.queue_capacity!=b.queue_capacity||a.queue_slots_per_level!=b.queue_slots_per_level||
           a.recipe!=b.recipe||old_recipe.inputs.front().item!=new_recipe.inputs.front().item||
           old_recipe.outputs.front().item!=new_recipe.outputs.front().item)
            throw std::runtime_error("更改生产队列容量、配方标识或物品类型需要重建会话");
    }
}
}
