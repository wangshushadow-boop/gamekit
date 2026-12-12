#include "nautilus/systems/construction_system.hpp"
#include "nautilus/organizations.hpp"
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/player_assets_system.hpp"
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
}

uint32_t ConstructionSystem::craft(const ActorRuntime& actor, uint32_t kind,bool near_shop) {
    if(!actor.acting_player_id())return NAUTILUS_OWNERSHIP_REQUIRED;
    const auto* def = config_.home.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    if (!near_shop) return NAUTILUS_SHOP_FAR;
    const auto plan=gamekit::production::make_plan(def->kit_recipe);
    if(!plan)return NAUTILUS_INVALID_ARGUMENT;
    return assets_.craft(actor.id,plan.value);
}

bool ConstructionSystem::can_place(Vec3 p, uint32_t kind) const {
    const double radius = spatial_.building_radius(kind);
    if (!environment_.clear_building_site(p,radius)) return false;
    for(const auto& hit:spatial_.cells().range_candidates(p,spatial_.obstacle_extent()+radius+.1,layer(Layer::building))){
        const auto& building=buildings_.at(hit.payload);
        if(spatial_.distance(p,building.p)<spatial_.building_radius(building.kind)+radius+.1)return false;
    }
    return true;
}

bool ConstructionSystem::preview(const ActorRuntime& actor, uint32_t kind, double rotation_rad,
                                 nautilus_building& out) const {
    out = {};
    const auto* def = config_.home.building(kind);
    if (!actor.acting_player_id()||!def || !std::isfinite(rotation_rad)) return false;
    const Pose& player = actor.pose;
    auto pose = player;
    // 朝向决定选址；旋转只修改目标点切平面上的建筑朝向。
    advance(pose, 2.5 / config_.radius);
    turn(pose, rotation_rad);
    out = {pose.p, pose.f, 0, kind, 0};
    return spatial_.distance(player.p, pose.p) >= def->radius_m + config_.player_radius_m &&
           can_place(pose.p, kind);
}

uint32_t ConstructionSystem::place(const ActorRuntime& actor, uint32_t kind, double rotation_rad,uint32_t scope) {
    if(scope>NAUTILUS_ASSET_SHARED)return NAUTILUS_PLACE_BLOCKED;
    const auto org=scope==NAUTILUS_ASSET_SHARED?managed_organization(actor):0;
    if(scope==NAUTILUS_ASSET_SHARED&&!org)return NAUTILUS_OWNERSHIP_REQUIRED;
    const auto* def = config_.home.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    if (!assets_.owned_count(actor.id,def->kit_item())) return NAUTILUS_NEED_MATERIALS;
    if (buildings_.size() >= max_buildings) return NAUTILUS_BUILDING_LIMIT;
    nautilus_building building{};
    if (!preview(actor, kind, rotation_rad, building)) return NAUTILUS_PLACE_BLOCKED;
    // 提前预留内存。扣除套件后只执行不会分配内存的状态提交。
    buildings_.reserve(buildings_.size() + 1);
    SceneEntities::Reservation reservation(entities_,EntityKind::building);
    building.id=reservation.id();
    auto [entry,inserted]=access_.emplace(building.id,BuildingAccess{org?0:actor.acting_player_id(),1,org,scope,1,{}});
    if(!inserted)throw std::logic_error("duplicate building access");
    try{
        spatial_.cells().put(building.id,building.p,Layer::building,buildings_.size());
        if(!assets_.consume_one(actor.id,def->kit_item())){
            spatial_.cells().erase(building.id);access_.erase(entry);return NAUTILUS_NEED_MATERIALS;
        }
    }catch(...){spatial_.cells().erase(building.id);access_.erase(entry);throw;}
    reservation.commit();
    buildings_.push_back(building);
    spatial_.invalidate_obstacles();
    return NAUTILUS_PLACED;
}

uint32_t ConstructionSystem::permissions(const ActorRuntime& actor,const BuildingAccess& access)const noexcept{
    const auto player=actor.acting_player_id();
    if(access.scope==NAUTILUS_ASSET_SHARED)return organizations_?organizations_->permissions(access.organization,player):0;
    return access.permissions(player);
}

uint64_t ConstructionSystem::managed_organization(const ActorRuntime& actor)const noexcept{
    if(!organizations_)return 0;
    const auto player=actor.acting_player_id();
    const auto org=organizations_->membership(player);
    return org&&(organizations_->permissions(org,player)&NAUTILUS_ASSET_MANAGE)?org:0;
}

std::vector<nautilus_building>::const_iterator ConstructionSystem::nearest_building(Vec3 position,uint64_t id)const{
    auto best = buildings_.end();
    double nearest = config_.reach;
    for(const auto& hit:spatial_.cells().range_candidates(position,nearest+spatial_.obstacle_extent(),layer(Layer::building))){
        auto it=buildings_.begin()+hit.payload;
        if (id && id != it->id) continue;
        const double d = spatial_.distance(position, it->p) - spatial_.building_radius(it->kind);
        if (d <= nearest) {
            nearest = d;
            best = it;
        }
    }
    return best;
}

const nautilus_building* ConstructionSystem::reachable_building(const ActorRuntime& actor,uint64_t id)const{
    if(!actor.acting_player_id())return nullptr;
    const auto it=nearest_building(actor.pose.p,id);
    return it==buildings_.end()?nullptr:&*it;
}

uint32_t ConstructionSystem::remove(const ActorRuntime& actor, uint64_t id) {
    const auto best=nearest_building(actor.pose.p,id);
    if (best == buildings_.end()) return NAUTILUS_NO_BUILDING;
    const auto status=removal_status(best->id,permissions(actor,access_.at(best->id)));
    if(status!=NAUTILUS_REMOVED)return status;
    const auto& def = *config_.home.building(best->kind);
    if (assets_.give(actor.id,def.kit_item()) != gamekit::inventory::InventoryError::none) return NAUTILUS_BAG_FULL;
    assets_.erase_warehouse(best->id);
    entities_.retire(best->id,EntityKind::building);
    spatial_.cells().erase(best->id);
    access_.erase(best->id);
    for(auto it=buildings_.erase(best);it!=buildings_.end();++it)
        spatial_.cells().put(it->id,it->p,Layer::building,size_t(it-buildings_.begin()));
    spatial_.invalidate_obstacles();
    return NAUTILUS_REMOVED;
}

bool ConstructionSystem::restore(const PlanetProgress& state) {
    if (state.buildings.size() > max_buildings)
        return false;
    for (const auto& b : state.buildings) {
        if (b.reserved || !config_.home.building(b.kind) || !b.id ||
            !valid_pose({b.p, b.f}) || !can_place(b.p, b.kind) ||
            std::any_of(buildings_.begin(), buildings_.end(), [&](const auto& existing) { return existing.id == b.id; }))
            return false;
        spatial_.cells().put(b.id,b.p,Layer::building,buildings_.size());
        buildings_.push_back(b);
    }
    if(state.building_access.size()!=buildings_.size())return false;
    for(const auto& row:state.building_access){
        const auto& a=row.access;
        const auto b=std::find_if(buildings_.begin(),buildings_.end(),[&](const auto& v){return v.id==row.building_id;});
        if(b==buildings_.end()||!a.level||a.level>config_.home.building(b->kind)->max_level)return false;
        if(!a.revision||a.scope>NAUTILUS_ASSET_SHARED||a.grants.size()>128||
           (a.scope==NAUTILUS_ASSET_SHARED?(!a.organization||a.owner):(a.organization||!a.owner))||
           (a.scope!=NAUTILUS_ASSET_PRIVATE&&!a.grants.empty())||
           std::none_of(buildings_.begin(),buildings_.end(),[&](const auto& b){return b.id==row.building_id;}))return false;
        for(const auto& [member,rights]:a.grants)if(!member||member==a.owner||!rights||(rights&~NAUTILUS_ASSET_PUBLIC_RIGHTS))return false;
        if(!access_.emplace(row.building_id,a).second)return false;
    }
    return true;
}

void ConstructionSystem::capture(PlanetProgress& state) const {
    state.buildings = buildings_;
    state.building_access.clear();
    for(const auto& [id,access]:access_)state.building_access.push_back({id,access});
}
uint32_t ConstructionSystem::removal_status(uint64_t id,uint32_t rights)const{
    if(!(rights&NAUTILUS_ASSET_REMOVE))return NAUTILUS_OWNERSHIP_REQUIRED;
    return environment_.facility_occupied(id)?NAUTILUS_FACILITY_OCCUPIED:NAUTILUS_REMOVED;
}
nautilus_error ConstructionSystem::upgrade_status(const BuildingAccess& state,const nautilus_building& b,uint32_t rights,uint64_t revision)const{
    if(!(rights&NAUTILUS_ASSET_MANAGE))return NAUTILUS_DENIED;
    if(!revision||state.revision!=revision||state.revision==UINT64_MAX)return NAUTILUS_STALE_REVISION;
    const auto& def=*config_.home.building(b.kind);
    if(state.level>=def.max_level)return NAUTILUS_DENIED;
    // 升级不改变占地，空设施才可变更容量和配方速度；避免改动已投入的生产。
    if(environment_.facility_occupied(b.id))return NAUTILUS_FACILITY_BUSY;
    return NAUTILUS_OK;
}
nautilus_error ConstructionSystem::scope_status(const ActorRuntime& actor,uint64_t id,const BuildingAccess& a,uint32_t rights,uint32_t scope,uint64_t revision)const{
    if(!(rights&NAUTILUS_ASSET_MANAGE))return NAUTILUS_DENIED;
    if(a.revision!=revision||a.revision==UINT64_MAX)return NAUTILUS_STALE_REVISION;
    if(a.scope==scope)return NAUTILUS_OK;
    // 组织资产不允许成员私有化；须按组织规则拆除、回收或重建。
    if(a.scope==NAUTILUS_ASSET_SHARED)return NAUTILUS_DENIED;
    const auto org=scope==NAUTILUS_ASSET_SHARED?managed_organization(actor):0;
    if(scope==NAUTILUS_ASSET_SHARED&&!org)return NAUTILUS_DENIED;
    // 禁止通过权限切换私有化已有公共物资或正在执行的任务。
    if(environment_.facility_occupied(id))return NAUTILUS_FACILITY_BUSY;
    return NAUTILUS_OK;
}
void ConstructionSystem::describe_actions(const ActorRuntime& actor,const nautilus_building& b,const BuildingAccess& a,uint32_t rights,BuildingActions& out)const{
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
nautilus_error ConstructionSystem::upgrade(const ActorRuntime& actor,uint64_t id,uint64_t revision){
    const auto* b=reachable_building(actor,id);if(!b||!id)return NAUTILUS_OUT_OF_REACH;
    auto& state=access_.at(id);
    const auto status=upgrade_status(state,*b,permissions(actor,state),revision);
    if(status!=NAUTILUS_OK)return status;
    const auto& def=*config_.home.building(b->kind);
    const auto materials=upgrade_materials(def,state.level);
    if(!assets_.consume_materials(actor.id,materials))return NAUTILUS_NO_MATERIALS;
    if(def.warehouse)assets_.erase_warehouse(id);
    ++state.level;++state.revision;spatial_.invalidate_obstacles();return NAUTILUS_OK;
}
nautilus_error ConstructionSystem::set_access(const ActorRuntime& actor,uint64_t id,uint32_t scope,uint64_t revision){
    if(scope>NAUTILUS_ASSET_SHARED||!id||!revision)return NAUTILUS_INVALID_ARGUMENT;
    const auto* building=reachable_building(actor,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    auto& a=access_.at(id);
    const auto status=scope_status(actor,id,a,permissions(actor,a),scope,revision);
    if(status!=NAUTILUS_OK||a.scope==scope)return status;
    const auto org=scope==NAUTILUS_ASSET_SHARED?managed_organization(actor):0;
    a.scope=scope;a.organization=org;if(org)a.owner=0;a.grants.clear();++a.revision;return NAUTILUS_OK;
}
nautilus_error ConstructionSystem::grant(const ActorRuntime& actor,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){
    if(!id||!member||!revision||(rights&~NAUTILUS_ASSET_PUBLIC_RIGHTS))return NAUTILUS_INVALID_ARGUMENT;
    if(!reachable_building(actor,id))return NAUTILUS_OUT_OF_REACH;
    auto& a=access_.at(id);
    if(!can_grant(a,permissions(actor,a))||member==a.owner)return NAUTILUS_DENIED;
    if(a.revision!=revision||a.revision==UINT64_MAX)return NAUTILUS_STALE_REVISION;
    constexpr uint32_t claim_rights=NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_CLAIM;
    if((rights&claim_rights)!=claim_rights&&environment_.has_private_job(id,member))return NAUTILUS_FACILITY_BUSY;
    if(!rights)a.grants.erase(member);
    else{
        if(a.grants.size()>=128&&!a.grants.contains(member))return NAUTILUS_NO_SPACE;
        a.grants[member]=rights;
    }
    ++a.revision;return NAUTILUS_OK;
}

}
