#include "nautilus/systems/construction_system.hpp"
#include "nautilus/systems/world_system.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nautilus {
namespace {
std::array<InventorySystem::Material,2> upgrade_materials(const BuildingDefinition& def,uint32_t level){
    return {{{"nautilus_wood",def.upgrade_wood*level},{"nautilus_stone",def.upgrade_stone*level}}};
}
bool can_grant(const BuildingAccess& access,uint32_t rights){
    return (rights&NAUTILUS_ASSET_MANAGE)&&access.scope==NAUTILUS_ASSET_PRIVATE;
}
constexpr uint64_t max_building_id = 9007199254740991ULL; // Web 客户端也能精确表示
}

uint32_t ConstructionSystem::craft(WorldSystem& world, const ActorRuntime& actor, uint32_t kind) {
    if(!WorldSystem::principal(actor))return NAUTILUS_OWNERSHIP_REQUIRED;
    const auto* def = world.config_.home.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    if (!world.near_shop(actor)) return NAUTILUS_SHOP_FAR;
    return world.assets_.craft(actor.id,def->wood, def->stone, def->kit_item);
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

bool ConstructionSystem::preview(const WorldSystem& world, const ActorRuntime& actor, uint32_t kind, double rotation_rad,
                                 nautilus_building& out) const {
    out = {};
    const auto* def = world.config_.home.building(kind);
    if (!WorldSystem::principal(actor)||!def || !std::isfinite(rotation_rad)) return false;
    const Pose& player = actor.pose;
    auto pose = player;
    // 朝向决定选址；旋转只修改目标点切平面上的建筑朝向。
    advance(pose, 2.5 / world.config_.radius);
    turn(pose, rotation_rad);
    out = {pose.p, pose.f, 0, kind, 0};
    return world.distance(player.p, pose.p) >= def->radius_m + world.config_.player_radius_m &&
           can_place(world, pose.p, kind);
}

uint32_t ConstructionSystem::place(WorldSystem& world, const ActorRuntime& actor, uint32_t kind, double rotation_rad,uint32_t scope) {
    if(scope>NAUTILUS_ASSET_SHARED)return NAUTILUS_PLACE_BLOCKED;
    const auto org=scope==NAUTILUS_ASSET_SHARED?world.organization(actor):0;
    if(scope==NAUTILUS_ASSET_SHARED&&(!org||!(world.organizations_->permissions(org,WorldSystem::principal(actor))&NAUTILUS_ASSET_MANAGE)))return NAUTILUS_OWNERSHIP_REQUIRED;
    const auto* def = world.config_.home.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    if (!world.assets_.owned_count(actor.id,def->kit_item)) return NAUTILUS_NEED_MATERIALS;
    if (buildings_.size() >= max_buildings || next_id_ > max_building_id) return NAUTILUS_BUILDING_LIMIT;
    nautilus_building building{};
    if (!preview(world, actor, kind, rotation_rad, building)) return NAUTILUS_PLACE_BLOCKED;
    // 提前预留内存。扣除套件后只执行不会分配内存的状态提交。
    buildings_.reserve(buildings_.size() + 1);
    building.id=next_id_;
    auto [entry,inserted]=access_.emplace(building.id,BuildingAccess{org?0:WorldSystem::principal(actor),1,org,scope,1,{}});
    if(!inserted)throw std::logic_error("duplicate building access");
    try{
        if(!world.assets_.consume_one(actor.id,def->kit_item)){access_.erase(entry);return NAUTILUS_NEED_MATERIALS;}
    }catch(...){access_.erase(entry);throw;}
    ++next_id_;
    buildings_.push_back(building);
    world.invalidate_obstacles();
    return NAUTILUS_PLACED;
}

uint32_t ConstructionSystem::remove(WorldSystem& world, const ActorRuntime& actor, uint64_t id) {
    auto best = buildings_.end();
    double nearest = world.config_.reach;
    for (auto it = buildings_.begin(); it != buildings_.end(); ++it) {
        if (id && id != it->id) continue;
        const double d = world.distance(actor.pose.p, it->p) - world.building_radius(it->kind);
        if (d <= nearest) {
            nearest = d;
            best = it;
        }
    }
    if (best == buildings_.end()) return NAUTILUS_NO_BUILDING;
    const auto status=world.removal_status(best->id,world.permissions(actor,best->id));
    if(status!=NAUTILUS_REMOVED)return status;
    const auto& def = *world.config_.home.building(best->kind);
    if (world.assets_.give(actor.id,def.kit_item) != gamekit::inventory::InventoryError::none) return NAUTILUS_BAG_FULL;
    world.erase_facility(best->id);
    access_.erase(best->id);buildings_.erase(best);
    world.invalidate_obstacles();
    return NAUTILUS_REMOVED;
}

bool ConstructionSystem::restore(const WorldSystem& world, const PlanetProgress& state) {
    if (state.buildings.size() > max_buildings || !state.next_building_id || state.next_building_id > max_building_id + 1)
        return false;
    for (const auto& b : state.buildings) {
        if (b.reserved || !world.config_.home.building(b.kind) || !b.id || b.id >= state.next_building_id ||
            !valid_pose({b.p, b.f}) || !can_place(world, b.p, b.kind) ||
            std::any_of(buildings_.begin(), buildings_.end(), [&](const auto& existing) { return existing.id == b.id; }))
            return false;
        buildings_.push_back(b);
    }
    if(state.building_access.size()!=buildings_.size())return false;
    for(const auto& row:state.building_access){
        const auto& a=row.access;
        const auto b=std::find_if(buildings_.begin(),buildings_.end(),[&](const auto& v){return v.id==row.building_id;});
        if(b==buildings_.end()||!a.level||a.level>world.config_.home.building(b->kind)->max_level)return false;
        if(!a.revision||a.scope>NAUTILUS_ASSET_SHARED||a.grants.size()>128||
           (a.scope==NAUTILUS_ASSET_SHARED?(!a.organization||a.owner):(a.organization||!a.owner))||
           (a.scope!=NAUTILUS_ASSET_PRIVATE&&!a.grants.empty())||
           std::none_of(buildings_.begin(),buildings_.end(),[&](const auto& b){return b.id==row.building_id;}))return false;
        for(const auto& [member,rights]:a.grants)if(!member||member==a.owner||!rights||(rights&~NAUTILUS_ASSET_PUBLIC_RIGHTS))return false;
        if(!access_.emplace(row.building_id,a).second)return false;
    }
    next_id_ = state.next_building_id;
    return true;
}

void ConstructionSystem::capture(PlanetProgress& state) const {
    state.next_building_id = next_id_;
    state.buildings = buildings_;
    state.building_access.clear();
    for(const auto& [id,access]:access_)state.building_access.push_back({id,access});
}
uint32_t WorldSystem::removal_status(uint64_t id,uint32_t rights)const{
    if(!(rights&NAUTILUS_ASSET_REMOVE))return NAUTILUS_OWNERSHIP_REQUIRED;
    return facility_occupied(id)?NAUTILUS_FACILITY_OCCUPIED:NAUTILUS_REMOVED;
}
nautilus_error WorldSystem::upgrade_status(const BuildingAccess& state,const nautilus_building& b,uint32_t rights,uint64_t revision)const{
    if(!(rights&NAUTILUS_ASSET_MANAGE))return NAUTILUS_DENIED;
    if(!revision||state.revision!=revision||state.revision==UINT64_MAX)return NAUTILUS_STALE_REVISION;
    const auto& def=*config_.home.building(b.kind);
    if(state.level>=def.max_level)return NAUTILUS_DENIED;
    // 升级不改变占地，空设施才可变更容量和配方速度；避免改动已投入的生产。
    if(facility_occupied(b.id))return NAUTILUS_FACILITY_BUSY;
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::scope_status(const ActorRuntime& actor,uint64_t id,const BuildingAccess& a,uint32_t rights,uint32_t scope,uint64_t revision)const{
    if(!(rights&NAUTILUS_ASSET_MANAGE))return NAUTILUS_DENIED;
    if(a.revision!=revision||a.revision==UINT64_MAX)return NAUTILUS_STALE_REVISION;
    if(a.scope==scope)return NAUTILUS_OK;
    // 组织资产不允许成员私有化；须按组织规则拆除、回收或重建。
    if(a.scope==NAUTILUS_ASSET_SHARED)return NAUTILUS_DENIED;
    const auto org=scope==NAUTILUS_ASSET_SHARED?organization(actor):0;
    if(scope==NAUTILUS_ASSET_SHARED&&(!org||!(organizations_->permissions(org,WorldSystem::principal(actor))&NAUTILUS_ASSET_MANAGE)))return NAUTILUS_DENIED;
    // 禁止通过权限切换私有化已有公共物资或正在执行的任务。
    if(facility_occupied(id))return NAUTILUS_FACILITY_BUSY;
    return NAUTILUS_OK;
}
void WorldSystem::construction_actions(const ActorRuntime& actor,const nautilus_building& b,const BuildingAccess& a,uint32_t rights,BuildingActions& out)const{
    out.remove=removal_status(b.id,rights)==NAUTILUS_REMOVED;
    out.grant=can_grant(a,rights)&&a.revision!=UINT64_MAX;
    out.upgrade=false;
    if(upgrade_status(a,b,rights,a.revision)==NAUTILUS_OK){
        const auto materials=upgrade_materials(*config_.home.building(b.kind),a.level);
        out.upgrade=assets_.has_materials(actor.id,materials);
    }
    for(uint32_t scope=0;scope<out.change_scope.size();++scope)
        out.change_scope[scope]=scope!=a.scope&&scope_status(actor,b.id,a,rights,scope,a.revision)==NAUTILUS_OK;
}
nautilus_error ConstructionSystem::upgrade(WorldSystem& world,const ActorRuntime& actor,uint64_t id,uint64_t revision){
    const auto* b=world.reachable_building(actor,id);if(!b||!id)return NAUTILUS_OUT_OF_REACH;
    auto& state=access_.at(id);
    const auto status=world.upgrade_status(state,*b,world.permissions(actor,state),revision);
    if(status!=NAUTILUS_OK)return status;
    const auto& def=*world.config_.home.building(b->kind);
    const auto materials=upgrade_materials(def,state.level);
    if(!world.assets_.consume_materials(actor.id,materials))return NAUTILUS_NO_MATERIALS;
    if(def.warehouse)world.assets_.erase_warehouse(id);
    ++state.level;++state.revision;world.invalidate_obstacles();return NAUTILUS_OK;
}
nautilus_error ConstructionSystem::set_access(WorldSystem& world,const ActorRuntime& actor,uint64_t id,uint32_t scope,uint64_t revision){
    if(scope>NAUTILUS_ASSET_SHARED||!id||!revision)return NAUTILUS_INVALID_ARGUMENT;
    const auto* building=world.reachable_building(actor,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    auto& a=access_.at(id);
    const auto status=world.scope_status(actor,id,a,world.permissions(actor,a),scope,revision);
    if(status!=NAUTILUS_OK||a.scope==scope)return status;
    const auto org=scope==NAUTILUS_ASSET_SHARED?world.organization(actor):0;
    a.scope=scope;a.organization=org;if(org)a.owner=0;a.grants.clear();++a.revision;return NAUTILUS_OK;
}
nautilus_error ConstructionSystem::grant(WorldSystem& world,const ActorRuntime& actor,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){
    if(!id||!member||!revision||(rights&~NAUTILUS_ASSET_PUBLIC_RIGHTS))return NAUTILUS_INVALID_ARGUMENT;
    if(!world.reachable_building(actor,id))return NAUTILUS_OUT_OF_REACH;
    auto& a=access_.at(id);
    if(!can_grant(a,world.permissions(actor,a))||member==a.owner)return NAUTILUS_DENIED;
    if(a.revision!=revision||a.revision==UINT64_MAX)return NAUTILUS_STALE_REVISION;
    if(const auto task=world.production_jobs_.find(id);task!=world.production_jobs_.end()&&
       (rights&(NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_CLAIM))!=(NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_CLAIM))
        for(const auto& job:task->second)if(!job.collective_output&&job.initiator==member)return NAUTILUS_FACILITY_BUSY;
    if(!rights)a.grants.erase(member);
    else{
        if(a.grants.size()>=128&&!a.grants.contains(member))return NAUTILUS_NO_SPACE;
        a.grants[member]=rights;
    }
    ++a.revision;return NAUTILUS_OK;
}

}
