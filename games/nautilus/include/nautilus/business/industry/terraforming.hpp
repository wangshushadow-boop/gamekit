#pragma once

#include "gamekit/terrain/terrain.hpp"
#include "gamekit/water/water.hpp"
#include "nautilus/business/community/property.hpp"

namespace nautilus::business::industry::terraforming {

// 略过两极和重复经线。块编号为左上角在星球采样表中的下标加一。
inline constexpr uint32_t columns=8,rows=7;
bool valid_anchor(uint32_t id);
using community::property::AccessDecision;

struct TerrainView {
    uint64_t planet=0;
    uint32_t region_id=0;
    uint64_t revision=1;
    std::vector<int32_t> heights_cm;
    std::vector<double> volumes_m3;
    std::map<gamekit::terrain::Point,std::vector<gamekit::terrain::Cavity>> cavities;
    bool operator==(const TerrainView&)const=default;

    // 局部格编号为 y*columns+x。每格以一平方米折算水深和土方。
    std::optional<double> level_m(uint32_t cell)const;
    bool passable(uint32_t cell)const;
    bool supports(uint32_t cell,int32_t base_cm)const;
};

struct Edits {
    std::vector<gamekit::terrain::Edit> terrain; // 高差和净空均以厘米计。
    std::vector<gamekit::water::Exchange> water; // 可省略，否则每格一项，结算一秒。
    bool accept_downstream=false;
};

struct Plan {
    AccessDecision permit;
    Edits edits;
    TerrainView before,after;
    int32_t materials=0; // 块内挖方抵扣填方后，每不足一立方米按一份计。
    bool downstream_risk=false;
    std::vector<uint32_t> impacts;
};

class Service {
public:
    bool create(uint64_t planet,uint32_t region_id,std::vector<int32_t> heights_cm,
                std::vector<double> volumes_m3={});
    std::optional<TerrainView> view(uint64_t planet,uint32_t region_id)const;
    std::vector<TerrainView> regions(uint64_t planet)const;
    std::optional<Plan> plan_terraform(uint64_t planet,uint32_t region_id,const Edits&,
                                      uint64_t revision,const AccessDecision&)const;
    // 宿主重新核准施工许可，在候选状态上与材料、建筑复核一起提交。
    bool commit(const Plan&,const AccessDecision&);
    bool valid_for(const WorldDirectory&)const;
    void forget_planet(uint64_t planet);
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    std::map<std::pair<uint64_t,uint32_t>,TerrainView> regions_;
};

} // namespace nautilus::business::industry::terraforming
