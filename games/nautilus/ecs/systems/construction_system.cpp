#include "nautilus/ecs/systems/construction_system.hpp"
#include "gamekit/interaction/interaction.hpp"
#include "gamekit/placement/placement.hpp"
#include "nautilus/ecs/systems/spatial_system.hpp"
#include "nautilus/ecs/systems/player_assets_system.hpp"
#include <algorithm>
#include <cmath>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace placement = gamekit::placement;
namespace {
std::array<business::simulation::items::Material,2> upgrade_materials(const ItemRoles& roles,const BuildingDefinition& def,uint32_t level){
    return {{{roles.wood,def.upgrade_wood*level},{roles.stone,def.upgrade_stone*level}}};
}
nautilus_error access_result(acl::Error error){
    switch(error){
        case acl::Error::none:return NAUTILUS_OK;
        case acl::Error::denied:return NAUTILUS_DENIED;
        case acl::Error::stale:return NAUTILUS_STALE_REVISION;
        case acl::Error::full:return NAUTILUS_NO_SPACE;
        default:return NAUTILUS_INVALID_ARGUMENT;
    }
}
}

uint32_t ConstructionSystem::craft(const ActorRuntime& actor, uint32_t kind,bool near_shop) {
    if(!actor.acting_player_id())return NAUTILUS_OWNERSHIP_REQUIRED;
    const auto* def = config_.industry.construction.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    if (!near_shop) return NAUTILUS_SHOP_FAR;
    const auto plan=gamekit::production::make_plan(config_.industry.construction.recipes.at(def->kit_recipe));
    if(!plan)return NAUTILUS_INVALID_ARGUMENT;
    return assets_.craft(actor.id,plan.value);
}

bool ConstructionSystem::can_place(Vec3 p, uint32_t kind) const {
    const double radius = spatial_.building_radius(kind);
    if (!environment_.clear_building_site(p,radius)) return false;
    for(const auto& hit:spatial_.cells().range_candidates(p,spatial_.obstacle_extent()+radius+.1,layer(Layer::building))){
        const auto& building=buildings_.at(hit.payload);
        const auto result = placement::check_circles({radius}, {spatial_.building_radius(building.kind)},
                                                      spatial_.distance(p, building.p), .1);
        if (result != placement::Error::none) return false;
    }
    return true;
}

bool ConstructionSystem::preview(const ActorRuntime& actor, uint32_t kind, double rotation_rad,
                                 nautilus_building& out) const {
    out = {};
    const auto* def = config_.industry.construction.building(kind);
    if (!actor.acting_player_id()||!def || !std::isfinite(rotation_rad)) return false;
    const Pose& player = actor.pose;
    auto pose = player;
    // 朝向决定选址；旋转只修改目标点切平面上的建筑朝向。
    advance(pose, 2.5 / config_.radius);
    turn(pose, rotation_rad);
    out = {pose.p, pose.f, 0, kind, 0};
    const auto result = placement::check_circles({def->radius_m}, {config_.player_radius_m},
                                                  spatial_.distance(player.p, pose.p));
    return result == placement::Error::none && can_place(pose.p, kind);
}

uint32_t ConstructionSystem::place(const ActorRuntime& actor, uint32_t kind, double rotation_rad,uint32_t scope) {
    if(scope>NAUTILUS_ASSET_SHARED)return NAUTILUS_PLACE_BLOCKED;
    const auto user=context(actor);
    const bool shared=scope==NAUTILUS_ASSET_SHARED;
    if(!user.subject||(shared&&(!user.organization||!acl::allows(user.organization_rights,building_rules.manage))))
        return NAUTILUS_OWNERSHIP_REQUIRED;
    const auto* def = config_.industry.construction.building(kind);
    if (!def) return NAUTILUS_NO_BUILDING;
    const auto& kit=config_.industry.construction.kit_item(*def);
    if (!assets_.owned_count(actor.id,kit)) return NAUTILUS_NEED_MATERIALS;
    if (buildings_.size() >= max_buildings) return NAUTILUS_BUILDING_LIMIT;
    nautilus_building building{};
    if (!preview(actor, kind, rotation_rad, building)) return NAUTILUS_PLACE_BLOCKED;
    // 提前预留内存。扣除套件后只执行不会分配内存的状态提交。
    buildings_.reserve(buildings_.size() + 1);
    SceneEntities::Reservation reservation(entities_,EntityKind::building);
    building.id=reservation.id();
    const auto result=access_.create(building.id,static_cast<acl::AccessScope>(scope),
                                     shared?0:user.subject,shared?user.organization:0);
    if(result!=acl::Error::none)throw std::logic_error("invalid building access");
    const auto rollback=[&]{
        spatial_.cells().erase(building.id);
        levels_.erase(building.id);
        (void)access_.remove(building.id,1);
    };
    try{
        levels_.emplace(building.id,1);
        spatial_.cells().put(building.id,building.p,Layer::building,buildings_.size());
        if(!assets_.consume_one(actor.id,kit)){
            rollback();return NAUTILUS_NEED_MATERIALS;
        }
    }catch(...){rollback();throw;}
    reservation.commit();
    buildings_.push_back(building);
    spatial_.invalidate_obstacles();
    return NAUTILUS_PLACED;
}

acl::AccessContext ConstructionSystem::context(const ActorRuntime& actor)const noexcept{
    const auto player=actor.acting_player_id();
    const auto* member=organizations_?organizations_->membership(player):nullptr;
    if(!member)return {player};
    return {player,member->organization,asset_rights(member->role)};
}

uint32_t ConstructionSystem::permissions(const ActorRuntime& actor,uint64_t id)const noexcept{
    return access_.permissions(id,context(actor));
}

std::vector<nautilus_building>::const_iterator ConstructionSystem::nearest_building(
    Vec3 position,uint64_t id,BuildingFilter filter)const{
    namespace interaction = gamekit::interaction;
    const interaction::Query query{config_.reach,id};
    const auto candidate = [&](size_t index){
        const auto& b=buildings_.at(index);
        return interaction::Candidate{.id=b.id,.distance=spatial_.distance(position,b.p),
            .radius=spatial_.building_radius(b.kind),.available=!filter||filter(config_.industry.construction,b.kind)};
    };
    const auto& cells=spatial_.cells();
    if(id){
        const auto slot=cells.payload(id,Layer::building);
        if(!slot||query.check(candidate(*slot))!=interaction::Error::none)return buildings_.end();
        return buildings_.begin()+*slot;
    }
    const auto hits=cells.range_candidates(position,config_.reach+spatial_.obstacle_extent(),layer(Layer::building));
    // 空间结果按建筑槽位升序，逆序选择保留同距时取后者的规则。
    const auto best=query.select(std::views::reverse(hits),[&](const auto& hit){return candidate(hit.payload);});
    if(!best)return buildings_.end();
    return buildings_.begin()+cells.payload(best.id,Layer::building).value();
}

const nautilus_building* ConstructionSystem::reachable_building(const ActorRuntime& actor,uint64_t id,BuildingFilter filter)const{
    if(!actor.acting_player_id())return nullptr;
    const auto it=nearest_building(actor.pose.p,id,filter);
    return it==buildings_.end()?nullptr:&*it;
}

uint32_t ConstructionSystem::remove(const ActorRuntime& actor, uint64_t id) {
    const auto best=nearest_building(actor.pose.p,id);
    if (best == buildings_.end()) return NAUTILUS_NO_BUILDING;
    const auto status=removal_status(best->id,permissions(actor,best->id));
    if(status!=NAUTILUS_REMOVED)return status;
    const auto& def = *config_.industry.construction.building(best->kind);
    if (assets_.give(actor.id,config_.industry.construction.kit_item(def)) != gamekit::inventory::InventoryError::none) return NAUTILUS_BAG_FULL;
    assets_.erase_warehouse(best->id);
    entities_.retire(best->id,EntityKind::building);
    spatial_.cells().erase(best->id);
    if(access_.remove(best->id,access(best->id)->revision)!=acl::Error::none)
        throw std::logic_error("missing building access");
    levels_.erase(best->id);
    for(auto it=buildings_.erase(best);it!=buildings_.end();++it)
        spatial_.cells().put(it->id,it->p,Layer::building,size_t(it-buildings_.begin()));
    spatial_.invalidate_obstacles();
    return NAUTILUS_REMOVED;
}

bool ConstructionSystem::restore(const PlanetProgress& state) {
    if(!buildings_.empty()||state.buildings.size()>max_buildings||
       state.building_access.size()!=state.buildings.size())return false;
    acl::AccessSnapshot snapshot;
    std::map<uint64_t,uint32_t> levels;
    for(const auto& row:state.building_access){
        if(!snapshot.policies.emplace(row.building_id,row.access).second)return false;
        levels.emplace(row.building_id,row.level);
    }
    // 在候选场景中按顺序检查占地。每栋建筑只允许一条策略和一个等级。
    for(const auto& b:state.buildings){
        const auto* def=config_.industry.construction.building(b.kind);
        const auto it=levels.find(b.id);
        if(b.reserved||!def||!b.id||it==levels.end()||!it->second||it->second>def->max_level||
           !valid_pose({b.p,b.f})||!can_place(b.p,b.kind)||
           std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& existing){return existing.id==b.id;}))
            return false;
        spatial_.cells().put(b.id,b.p,Layer::building,buildings_.size());
        buildings_.push_back(b);
    }
    if(!access_.restore(std::move(snapshot)))return false;
    levels_.swap(levels);
    return true;
}

void ConstructionSystem::capture(PlanetProgress& state) const {
    state.buildings=buildings_;
    state.building_access.clear();
    state.building_access.reserve(levels_.size());
    for(const auto& [id,level]:levels_)state.building_access.push_back({id,*access(id),level});
}
uint32_t ConstructionSystem::removal_status(uint64_t id,uint32_t rights)const{
    if(!acl::allows(rights,NAUTILUS_ASSET_REMOVE))return NAUTILUS_OWNERSHIP_REQUIRED;
    return environment_.facility_occupied(id)?NAUTILUS_FACILITY_OCCUPIED:NAUTILUS_REMOVED;
}
nautilus_error ConstructionSystem::upgrade_status(const nautilus_building& b,uint32_t rights,uint64_t revision)const{
    if(!acl::allows(rights,building_rules.manage))return NAUTILUS_DENIED;
    const auto check=access_.check_revision(b.id,revision);
    if(check!=acl::Error::none)return access_result(check);
    const auto& def=*config_.industry.construction.building(b.kind);
    if(level(b.id)>=def.max_level)return NAUTILUS_DENIED;
    return environment_.facility_occupied(b.id)?NAUTILUS_FACILITY_BUSY:NAUTILUS_OK;
}

nautilus_error ConstructionSystem::scope_status(acl::AccessContext user,uint64_t id,acl::AccessScope scope,uint64_t revision)const{
    const auto check=access_.check_scope(id,user,revision,scope);
    if(check!=acl::Error::none)return access_result(check);
    // 已入库物资和生产中的任务不能随权限切换而改变归属。
    if(access(id)->scope!=scope&&environment_.facility_occupied(id))return NAUTILUS_FACILITY_BUSY;
    return NAUTILUS_OK;
}

void ConstructionSystem::describe_actions(const ActorRuntime& actor,const nautilus_building& b,uint32_t rights,BuildingActions& out)const{
    const auto user=context(actor);
    const auto& policy=*access(b.id);
    out.remove=removal_status(b.id,rights)==NAUTILUS_REMOVED;
    out.grant=access_.check_grant(b.id,user,policy.revision)==acl::Error::none;
    out.upgrade=false;
    if(upgrade_status(b,rights,policy.revision)==NAUTILUS_OK){
        const auto materials=upgrade_materials(config_.items.inventory.roles,*config_.industry.construction.building(b.kind),level(b.id));
        out.upgrade=assets_.has_materials(actor.id,materials);
    }
    for(uint32_t i=0;i<out.change_scope.size();++i){
        const auto scope=static_cast<acl::AccessScope>(i);
        out.change_scope[i]=scope!=policy.scope&&scope_status(user,b.id,scope,policy.revision)==NAUTILUS_OK;
    }
}

nautilus_error ConstructionSystem::upgrade(const ActorRuntime& actor,uint64_t id,uint64_t revision){
    const auto* b=reachable_building(actor,id);if(!b||!id)return NAUTILUS_OUT_OF_REACH;
    const auto status=upgrade_status(*b,permissions(actor,id),revision);
    if(status!=NAUTILUS_OK)return status;
    const auto& def=*config_.industry.construction.building(b->kind);
    auto& current=levels_.at(id);
    const auto materials=upgrade_materials(config_.items.inventory.roles,def,current);
    if(!assets_.consume_materials(actor.id,materials))return NAUTILUS_NO_MATERIALS;
    if(def.warehouse)assets_.erase_warehouse(id);
    // 同一场景内串行提交。升级和授权共用版本，扣料失败不推进版本。
    if(access_.touch(id,revision)!=acl::Error::none)throw std::logic_error("building revision changed during upgrade");
    ++current;
    spatial_.invalidate_obstacles();
    return NAUTILUS_OK;
}

nautilus_error ConstructionSystem::set_access(const ActorRuntime& actor,uint64_t id,uint32_t scope,uint64_t revision){
    if(scope>NAUTILUS_ASSET_SHARED||!id||!revision)return NAUTILUS_INVALID_ARGUMENT;
    if(!reachable_building(actor,id))return NAUTILUS_OUT_OF_REACH;
    const auto user=context(actor);
    const auto target=static_cast<acl::AccessScope>(scope);
    const auto status=scope_status(user,id,target,revision);
    if(status!=NAUTILUS_OK)return status;
    return access_result(access_.change_scope(id,user,revision,target));
}

nautilus_error ConstructionSystem::grant(const ActorRuntime& actor,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){
    if(!id||!member||!revision||(rights&~building_rules.grantable))return NAUTILUS_INVALID_ARGUMENT;
    if(!reachable_building(actor,id))return NAUTILUS_OUT_OF_REACH;
    const auto user=context(actor);
    const auto check=access_.check_grant(id,user,revision,member);
    if(check!=acl::Error::none)return access_result(check);
    constexpr uint32_t claim_rights=NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_CLAIM;
    if(!acl::allows(rights,claim_rights)&&environment_.has_private_job(id,member))return NAUTILUS_FACILITY_BUSY;
    return access_result(rights?access_.grant(id,user,revision,member,rights):access_.revoke(id,user,revision,member));
}
}
