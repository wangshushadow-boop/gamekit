#pragma once
#include "nautilus/nautilus_api.h"
#include <cstddef>
#include <vector>

namespace nautilus {
class WorldSystem;
struct PlanetProgress;
struct ActorRuntime;

// 每颗星球单独拥有建筑列表及递增实例 ID，世界系统提供地形、背包和设施服务。
class ConstructionSystem {
public:
    static constexpr size_t max_buildings = 128;
    uint32_t craft(WorldSystem& world, const ActorRuntime& actor, uint32_t kind);
    bool preview(const WorldSystem& world, const ActorRuntime& actor, uint32_t kind, double rotation_rad, nautilus_building& out) const;
    uint32_t place(WorldSystem& world, const ActorRuntime& actor, uint32_t kind, double rotation_rad);
    uint32_t remove(WorldSystem& world, const ActorRuntime& actor, uint64_t id);
    bool restore(const WorldSystem& world, const PlanetProgress& state);
    void capture(PlanetProgress& state) const;
    const auto& buildings() const noexcept { return buildings_; }
private:
    bool can_place(const WorldSystem& world, nautilus_vec3 position, uint32_t kind) const;
    std::vector<nautilus_building> buildings_;
    uint64_t next_id_ = 1;
};
}
