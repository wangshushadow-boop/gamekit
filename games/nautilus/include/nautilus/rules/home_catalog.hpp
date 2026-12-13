#pragma once
#include "gamekit/production/job.hpp"
#include "gamekit/production/recipe.hpp"
#include <algorithm>
#include <map>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace nautilus {
// 功能与建筑类型编号、名称及表现独立。
enum class FacilityCapability:uint32_t { none=0,storage=1,production=2 };
struct WarehouseDefinition {
    uint32_t slots{};
    uint64_t weight_g{};
    bool operator==(const WarehouseDefinition&)const=default;
    uint32_t capacity(uint32_t level)const noexcept{return slots*level;}
    uint64_t weight(uint32_t level)const noexcept{return weight_g*level;}
};
struct ProductionDefinition {
    uint32_t queue_capacity{},queue_slots_per_level{};
    double speed_per_level{};
    std::string recipe;
    uint32_t capacity(uint32_t level)const noexcept{return queue_capacity+(level-1)*queue_slots_per_level;}
    double speed(uint32_t level)const noexcept{return 1.+(level-1)*speed_per_level;}
};
struct BuildingDefinition {
    uint32_t id{};
    std::string name;
    std::string kit_recipe;
    uint32_t max_level=1,upgrade_wood=0,upgrade_stone=0;
    double radius_m{};
    std::optional<WarehouseDefinition> warehouse;
    std::optional<ProductionDefinition> production;
    bool housing=false,planetary_engine=false;
    int64_t power_output{};
    FacilityCapability capability()const noexcept{
        return warehouse?FacilityCapability::storage:production?FacilityCapability::production:FacilityCapability::none;
    }
};
struct HomeCatalog {
    std::string construction_tool;
    std::vector<BuildingDefinition> buildings;
    // 配方由目录统一持有，复制场景规则时建筑只保留稳定 ID。
    std::map<std::string,gamekit::production::Recipe> recipes;
    const std::string& kit_item(const BuildingDefinition& def)const{
        return recipes.at(def.kit_recipe).outputs.front().item;
    }
    void validate_update(const HomeCatalog& next)const;
    const BuildingDefinition* building(uint32_t kind)const noexcept{
        const auto it=std::lower_bound(buildings.begin(),buildings.end(),kind,[](const auto& b,uint32_t key){return b.id<key;});
        return it!=buildings.end()&&it->id==kind?&*it:nullptr;
    }
};
struct IndustryConfig {
    HomeCatalog construction;
    gamekit::production::Config production;
};
IndustryConfig load_industry_config(const std::filesystem::path& root);
}
