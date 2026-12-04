#include "nautilus/systems/construction_system.hpp"
#include "nautilus/systems/world_system.hpp"
#include <algorithm>
#include <cmath>

namespace nautilus {
namespace {
constexpr uint64_t max_building_id = 9007199254740991ULL; // Web 客户端也能精确表示
}

uint32_t ConstructionSystem::craft(WorldSystem& world, uint32_t kind) {
    const auto* def = world.config_.home.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    if (!world.near_shop()) return NAUTILUS_SHOP_FAR;
    return world.assets_.craft(def->wood, def->stone, def->kit_item);
}

bool ConstructionSystem::can_place(const WorldSystem& world, Vec3 p, uint32_t kind) const {
    const double radius = world.building_radius(kind);
    if (world.water_at(p) || world.distance(p, Pose{}.p) < radius + .5) return false;
    for (const auto& s : world.scenery())
        if (world.distance(p, s.p) < s.radius_m + radius + .1) return false;
    for (const auto& node : world.resources())
        if (world.distance(p, node.p) < world.resource_radius(node.kind) + radius + .1) return false;
    for (const auto& bush : world.bushes())
        if (world.distance(p, bush.p) < .55 + radius) return false;
    for (const auto& building : buildings_)
        if (world.distance(p, building.p) < world.building_radius(building.kind) + radius + .1) return false;
    return true;
}

bool ConstructionSystem::preview(const WorldSystem& world, uint32_t kind, double rotation_rad,
                                 nautilus_building& out) const {
    out = {};
    const auto* def = world.config_.home.building(kind);
    if (!def || !std::isfinite(rotation_rad)) return false;
    const Pose& player = world.actors_.player().pose;
    auto pose = player;
    // 朝向决定选址；旋转只修改目标点切平面上的建筑朝向。
    advance(pose, 2.5 / world.config_.radius);
    turn(pose, rotation_rad);
    out = {pose.p, pose.f, 0, kind, 0};
    return world.distance(player.p, pose.p) >= def->radius_m + world.config_.player_radius_m &&
           can_place(world, pose.p, kind);
}

uint32_t ConstructionSystem::place(WorldSystem& world, uint32_t kind, double rotation_rad) {
    const auto* def = world.config_.home.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    if (!world.assets_.player_item_count(def->kit_item)) return NAUTILUS_NEED_MATERIALS;
    if (buildings_.size() >= max_buildings || next_id_ > max_building_id) return NAUTILUS_BUILDING_LIMIT;
    nautilus_building building{};
    if (!preview(world, kind, rotation_rad, building)) return NAUTILUS_PLACE_BLOCKED;
    // 提前预留内存。扣除套件后只执行不会分配内存的状态提交。
    buildings_.reserve(buildings_.size() + 1);
    if (!world.assets_.take_item(def->kit_item)) return NAUTILUS_NEED_MATERIALS;
    building.id = next_id_++;
    buildings_.push_back(building);
    world.invalidate_obstacles();
    return NAUTILUS_PLACED;
}

uint32_t ConstructionSystem::remove(WorldSystem& world, uint64_t id) {
    auto best = buildings_.end();
    double nearest = world.config_.reach;
    for (auto it = buildings_.begin(); it != buildings_.end(); ++it) {
        if (id && id != it->id) continue;
        const double d = world.distance(world.actors_.player().pose.p, it->p) - world.building_radius(it->kind);
        if (d <= nearest) {
            nearest = d;
            best = it;
        }
    }
    if (best == buildings_.end()) return NAUTILUS_NO_BUILDING;
    if (world.facility_occupied(best->id)) return NAUTILUS_FACILITY_OCCUPIED;
    const auto& def = *world.config_.home.building(best->kind);
    if (world.assets_.add_player(def.kit_item, 1) != gamekit::inventory::InventoryError::none) return NAUTILUS_BAG_FULL;
    world.erase_facility(best->id);
    buildings_.erase(best);
    world.invalidate_obstacles();
    return NAUTILUS_REMOVED;
}

bool ConstructionSystem::restore(const WorldSystem& world, const PlanetProgress& state) {
    if (state.buildings.size() > max_buildings || !state.next_building_id || state.next_building_id > max_building_id + 1)
        return false;
    for (const auto& b : state.buildings) {
        if (b.reserved || !world.config_.home.building(b.kind) || !b.id || b.id >= state.next_building_id ||
            !valid_pose({b.p, b.f}) || !can_place(world, b.p, b.kind) ||
            world.distance(world.actors_.player().pose.p, b.p) < world.building_radius(b.kind) ||
            std::any_of(buildings_.begin(), buildings_.end(), [&](const auto& existing) { return existing.id == b.id; }))
            return false;
        buildings_.push_back(b);
    }
    next_id_ = state.next_building_id;
    return true;
}

void ConstructionSystem::capture(PlanetProgress& state) const {
    state.next_building_id = next_id_;
    state.buildings = buildings_;
}
}
