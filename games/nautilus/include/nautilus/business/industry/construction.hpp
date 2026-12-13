#pragma once

#include "nautilus/business/industry/terraforming.hpp"
#include "nautilus/rules/home_catalog.hpp"
#include <functional>

namespace nautilus::business::industry::construction {

using community::property::AccessDecision;
using terraforming::TerrainView;

struct BuildingView {
    uint64_t id,planet,owner;
    uint32_t region_id,kind,entrance;
    int32_t base_cm;
    std::vector<uint32_t> cells; // 按拼接顺序记录，首格是地基。入口不占地。
    uint64_t revision=1;
    uint32_t level=1;
    bool operator==(const BuildingView&)const=default;
};

struct Plan {
    BuildingView building;
    uint64_t terrain_revision;
    AccessDecision permit;
    std::vector<gamekit::production::Ingredient> cost;
    bool operator==(const Plan&)const=default;
};

class Service {
public:
    std::optional<Plan> plan_build(const HomeCatalog&,const TerrainView&,uint32_t kind,
        const std::vector<uint32_t>& cells,uint32_t entrance,uint64_t terrain_revision,const AccessDecision&)const;
    bool commit(const Plan&,const HomeCatalog&,const TerrainView&,const AccessDecision&);
    bool remove(uint64_t id,uint64_t revision,const AccessDecision&,bool occupied);
    std::optional<BuildingView> view(uint64_t id)const;
    std::vector<BuildingView> buildings(uint64_t planet)const;
    bool passable(const TerrainView&,uint32_t cell)const;
    // 候选地表必须继续支撑每个构件，并保留入口到地块边缘的通路。
    bool valid_for(const TerrainView&)const;
    bool valid_for(const std::function<bool(uint64_t)>& valid_player,const terraforming::Service&,const HomeCatalog&)const;
    bool references(uint64_t player)const;
    void forget_planet(uint64_t planet);
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    uint64_t next_id_=1;
    std::map<uint64_t,BuildingView> buildings_;
};

} // namespace nautilus::business::industry::construction
