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
