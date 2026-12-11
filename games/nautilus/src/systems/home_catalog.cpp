#include "nautilus/systems/home_catalog.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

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
    const auto docs = YAML::LoadAllFromFile(path.string());
    if (docs.size() != 1) throw std::runtime_error("家园目录必须为一个文档");
    const auto& root = docs.front();
    check_fields(root, {"schema_version", "construction_tool", "buildings", "warehouse_slots", "warehouse_weight_g", "production_queue_capacity", "queue_slots_per_level", "production_speed_per_level", "crop", "recipe"});
    HomeCatalog catalog;
    catalog.construction_tool = item_id(root, "construction_tool");
    const auto buildings = root["buildings"];
    if (root["schema_version"].as<int>() != 2 || !buildings.IsSequence() || buildings.size() != catalog.buildings.size())
        throw std::runtime_error("家园目录版本或建筑数量非法");
    std::unordered_set<std::string> kits;
    for (const auto& row : buildings) {
        check_fields(row, {"kind", "name", "kit_item", "wood", "stone", "radius_m", "max_level", "upgrade_wood", "upgrade_stone"});
        BuildingDefinition def;
        def.kind = count(row, "kind");
        def.name = row["name"].as<std::string>();
        def.kit_item = item_id(row, "kit_item");
        def.wood = count(row, "wood", true);
        def.stone = count(row, "stone", true);
        def.radius_m = positive(row, "radius_m", 32);
        def.max_level=count(row,"max_level");def.upgrade_wood=count(row,"upgrade_wood",true);def.upgrade_stone=count(row,"upgrade_stone",true);
        if(def.max_level>10||(def.max_level>1&&!def.upgrade_wood&&!def.upgrade_stone)||def.upgrade_wood>100000||def.upgrade_stone>100000)throw std::runtime_error("建筑升级配置非法");
        if (def.name.empty() || def.name.size() >= 64 || (!def.wood && !def.stone) ||
            def.kind > catalog.buildings.size() || catalog.building(def.kind) || !kits.insert(def.kit_item).second)
            throw std::runtime_error("无效或重复的建筑定义");
        catalog.buildings[def.kind - 1] = std::move(def);
    }
    catalog.warehouse_slots = count(root, "warehouse_slots");
    catalog.warehouse_weight_g = root["warehouse_weight_g"].as<uint64_t>();
    if (!catalog.warehouse_weight_g || catalog.warehouse_slots > 4096) throw std::runtime_error("仓库容量非法");
    catalog.production_queue_capacity=count(root,"production_queue_capacity");
    catalog.queue_slots_per_level=count(root,"queue_slots_per_level",true);
    catalog.production_speed_per_level=positive(root,"production_speed_per_level",10.);
    if(catalog.production_queue_capacity>128||catalog.queue_slots_per_level>128||catalog.queue_capacity(10)>128||catalog.warehouse_slots>4096/catalog.buildings[2].max_level||catalog.warehouse_weight_g>UINT64_MAX/catalog.buildings[2].max_level)
        throw std::runtime_error("设施升级容量超限");
    const auto crop = root["crop"];
    check_fields(crop, {"seed_item", "output_item", "output_count", "growth_s"});
    catalog.crop = {item_id(crop, "seed_item"), item_id(crop, "output_item"), count(crop, "output_count"),
                    positive(crop, "growth_s", 31536000.)};
    const auto recipe = root["recipe"];
    check_fields(recipe, {"input_item", "input_count", "output_item", "output_count", "duration_s", "heal_hp"});
    catalog.recipe = {item_id(recipe, "input_item"), item_id(recipe, "output_item"), count(recipe, "input_count"),
                      count(recipe, "output_count"), positive(recipe, "duration_s", 31536000.), positive(recipe, "heal_hp", 1e6)};
    return catalog;
}
}
