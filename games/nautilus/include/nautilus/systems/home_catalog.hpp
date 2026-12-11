#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace nautilus {
struct BuildingDefinition {
    uint32_t kind{};
    std::string name, kit_item;
    uint32_t wood{}, stone{};
    uint32_t max_level=1,upgrade_wood=0,upgrade_stone=0;
    double radius_m{};
};

struct CropDefinition {
    std::string seed_item, output_item;
    uint32_t output_count{};
    double growth_s{};
};

struct RecipeDefinition {
    std::string input_item, output_item;
    uint32_t input_count{}, output_count{};
    double duration_s{}, heal_hp{};
};

struct HomeCatalog {
    std::string construction_tool;
    std::array<BuildingDefinition, 5> buildings{};
    uint32_t warehouse_slots{};
    uint64_t warehouse_weight_g{};
    uint32_t production_queue_capacity=1,queue_slots_per_level=0;
    double production_speed_per_level=0;
    uint32_t queue_capacity(uint32_t level)const noexcept{return production_queue_capacity+(level-1)*queue_slots_per_level;}
    uint32_t warehouse_capacity(uint32_t level)const noexcept{return warehouse_slots*level;}
    uint64_t warehouse_weight(uint32_t level)const noexcept{return warehouse_weight_g*level;}
    CropDefinition crop;
    RecipeDefinition recipe;

    const BuildingDefinition* building(uint32_t kind) const noexcept {
        if (!kind || kind > buildings.size()) return nullptr;
        const auto& def = buildings[kind - 1];
        return def.kind == kind ? &def : nullptr;
    }
};

HomeCatalog load_home_catalog(const std::filesystem::path& path);
}
