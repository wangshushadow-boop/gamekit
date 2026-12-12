#pragma once
#include "gamekit/access_control/access_control.hpp"
#include "nautilus/rules/organizations.hpp"
#include "nautilus/ecs/world/entities.hpp"
#include <memory>
#include "nautilus/universe_types.hpp"
#include <array>
#include <cstddef>
#include <map>
#include <vector>

namespace nautilus {
class SpatialSystem;
class PlayerAssetsSystem;
struct Config;
struct ActorRuntime;
struct HomeCatalog;

// 针对当前会话投影建筑操作，物品、数量和目标成员在命令执行时校验。
struct BuildingActions {
    bool deposit{},withdraw{},start_job{},remove{},upgrade{},grant{};
    std::array<bool,NAUTILUS_ASSET_SHARED+1> change_scope{};
};
// 星球提供只读选址与设施查询，建筑系统不持有地表或生产队列。
class ConstructionEnvironment {
public:
    virtual bool clear_building_site(Vec3 position,double radius)const=0;
    virtual bool facility_occupied(uint64_t building_id)const=0;
    virtual bool has_private_job(uint64_t building_id,uint64_t member)const=0;
protected:
    ~ConstructionEnvironment()=default;
};

// 每颗星球单独拥有建筑实例、权限和递增 ID。
class ConstructionSystem {
public:
    void set_organizations(OrganizationView snapshot){organizations_=std::move(snapshot);}
    ConstructionSystem(const Config& config,SpatialSystem& spatial,PlayerAssetsSystem& assets,
        const ConstructionEnvironment& environment,SceneEntities entities)
        :config_(config),spatial_(spatial),assets_(assets),environment_(environment),entities_(std::move(entities)){}
    static constexpr size_t max_buildings = 128;
    uint32_t craft(const ActorRuntime& actor, uint32_t kind,bool near_shop);
    bool preview(const ActorRuntime& actor, uint32_t kind, double rotation_rad, nautilus_building& out) const;
    uint32_t place(const ActorRuntime& actor, uint32_t kind, double rotation_rad,uint32_t scope);
    uint32_t remove(const ActorRuntime& actor, uint64_t id);
    bool restore(const PlanetProgress& state);
    void capture(PlanetProgress& state) const;
    const auto& buildings() const noexcept { return buildings_; }
    const acl::AccessPolicy* access(uint64_t id)const noexcept{return access_.policy(id);}
    uint32_t level(uint64_t id)const noexcept{
        const auto it=levels_.find(id);return it==levels_.end()?1:it->second;
    }
    nautilus_error upgrade(const ActorRuntime&,uint64_t id,uint64_t expected_revision);
    nautilus_error set_access(const ActorRuntime&,uint64_t id,uint32_t scope,uint64_t expected_revision);
    nautilus_error grant(const ActorRuntime&,uint64_t id,uint64_t member,uint32_t rights,uint64_t expected_revision);
    uint32_t permissions(const ActorRuntime&,uint64_t id)const noexcept;
    using BuildingFilter = bool (*)(const HomeCatalog&,uint32_t kind);
    const nautilus_building* reachable_building(const ActorRuntime&,uint64_t id,BuildingFilter filter=nullptr)const;
    void describe_actions(const ActorRuntime&,const nautilus_building&,uint32_t rights,BuildingActions&)const;
private:
    acl::AccessContext context(const ActorRuntime&)const noexcept;
    std::vector<nautilus_building>::const_iterator nearest_building(Vec3 position,uint64_t id,BuildingFilter filter=nullptr)const;
    uint32_t removal_status(uint64_t id,uint32_t rights)const;
    nautilus_error upgrade_status(const nautilus_building&,uint32_t rights,uint64_t revision)const;
    nautilus_error scope_status(acl::AccessContext,uint64_t id,acl::AccessScope scope,uint64_t revision)const;
    bool can_place(Vec3 position, uint32_t kind) const;
    const Config& config_;
    SpatialSystem& spatial_;
    PlayerAssetsSystem& assets_;
    OrganizationView organizations_;
    const ConstructionEnvironment& environment_;
    std::vector<nautilus_building> buildings_;
    acl::AccessControl access_{building_rules};
    std::map<uint64_t,uint32_t> levels_;
    SceneEntities entities_;
};
}
