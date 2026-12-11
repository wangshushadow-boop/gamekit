#pragma once
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/construction_system.hpp"
#include "nautilus/systems/player_assets_system.hpp"
#include "nautilus/planet.hpp"
#include "nautilus/organizations.hpp"
#include <array>
#include <map>
#include "nautilus/universe_types.hpp"
namespace nautilus {
// 针对当前会话投影建筑操作，物品、数量和目标成员在命令执行时校验。
struct BuildingActions {
    bool deposit{},withdraw{},start_job{},remove{},upgrade{},grant{};
    std::array<bool,NAUTILUS_ASSET_SHARED+1> change_scope{};
};
// 星球内资源、植物、家园与探索状态的唯一权威；空间索引由 SpatialSystem 维护。
class WorldSystem {
public:
    WorldSystem(const Config& config,const SystemScheduler& scheduler,SpatialSystem& spatial,
        const Planet& planet,ActorRegistry& actors,PlayerAssetsSystem& assets,MessageSink messages={},const OrganizationDirectory* organizations=nullptr)
        :config_(config),scheduler_(scheduler),spatial_system_(spatial),planet_(planet),actors_(actors),assets_(assets),messages_(messages),organizations_(organizations){}
    void initialize();
    static uint64_t principal(const ActorRuntime& actor)noexcept{
        return actor.present()&&actor.mode!=NAUTILUS_REST?actor.controller.player_id:0;
    }
    uint32_t permissions(const ActorRuntime& actor,uint64_t id)const noexcept{
        const auto* access=construction_.access(id);return access?permissions(actor,*access):0;
    }
    uint32_t permissions(const ActorRuntime& actor,const BuildingAccess& access)const noexcept{
        return access.scope==NAUTILUS_ASSET_SHARED?(organizations_?organizations_->permissions(access.organization,principal(actor)):0):access.permissions(principal(actor));
    }
    uint64_t organization(const ActorRuntime& actor)const noexcept{return organizations_?organizations_->membership(principal(actor)):0;}
    nautilus_error upgrade_building(const ActorRuntime& actor,uint64_t id,uint64_t revision){return construction_.upgrade(*this,actor,id,revision);}
    nautilus_error production_jobs(const ActorRuntime&,uint64_t,std::vector<nautilus_production_job>&)const;
    uint32_t building_level(uint64_t id)const noexcept{const auto* a=construction_.access(id);return a?a->level:1;}
    nautilus_error building_access(const ActorRuntime&,uint64_t,nautilus_asset_access&,BuildingActions* actions=nullptr)const;
    nautilus_error set_building_access(const ActorRuntime& actor,uint64_t id,uint32_t scope,uint64_t revision){
        return construction_.set_access(*this,actor,id,scope,revision);
    }
    nautilus_error grant_building_access(const ActorRuntime& actor,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){
        return construction_.grant(*this,actor,id,member,rights,revision);
    }
    bool near_shop(const ActorRuntime& actor)const{return distance(actor.pose.p,home_)<=config_.shop_reach;}
    nautilus_error facility_action(const ActorRuntime& player,uint64_t building_id,uint32_t operation,uint64_t item_id,uint32_t quantity);
    nautilus_error facility_state(const ActorRuntime& player,uint64_t building_id,nautilus_facility_state& out) const;
    nautilus_error warehouse_items(const ActorRuntime& player,uint64_t building_id,std::vector<nautilus_player_item>& out) const;
    void interact(const ActorRuntime& player);
    void plant(const ActorRuntime& player);
    uint32_t craft(const ActorRuntime& player,uint32_t kind);
    bool preview_building(const ActorRuntime& player,uint32_t kind,double rotation_rad,nautilus_building& out) const;
    uint32_t place_building(const ActorRuntime& player,uint32_t kind,double rotation_rad=0.,uint32_t scope=NAUTILUS_ASSET_PUBLIC);
    uint32_t remove_building(const ActorRuntime& player,uint64_t id=0);
    bool can_gather_resource(const ActorRuntime& player,const nautilus_resource& resource)const;
    void collect_resource(const ActorRuntime& player,size_t index);
    void rebuild_spatial();
    void refresh_obstacles(){spatial_system_.refresh_obstacles(scenery_,resources_,construction_.buildings());}
    void advance_cooldowns(double dt,double growth);
    void update_ecology();
    bool water_at(Vec3 p)const;
    Vec3 rock()const noexcept{return rock_;}
    Vec3 home()const noexcept{return home_;}
    uint64_t friendship()const noexcept{return friendship_;}
    const auto& bushes()const noexcept{return bushes_;}
    const auto& resources()const noexcept{return resources_;}
    const auto& scenery()const noexcept{return scenery_;}
    const auto& buildings()const noexcept{return construction_.buildings();}
    nautilus_home_state home_state(const ActorRuntime& player,uint64_t planet_id,double day_fraction)const;
    nautilus_planet_state planet_state(uint32_t weather,uint32_t collection_mask=0)const;
    void capture(PlanetProgress& out)const;
    bool validate_progress(const PlanetProgress& world)const;
    bool restore_progress(const PlanetProgress& world);
private:
    const nautilus_building* reachable_building(const ActorRuntime&,uint64_t id)const;
    const nautilus_building* reachable_facility(const ActorRuntime& player,uint64_t building_id) const;
    void construction_actions(const ActorRuntime&,const nautilus_building&,const BuildingAccess&,uint32_t rights,BuildingActions&)const;
    uint32_t removal_status(uint64_t id,uint32_t rights)const;
    nautilus_error upgrade_status(const BuildingAccess&,const nautilus_building&,uint32_t rights,uint64_t revision)const;
    nautilus_error scope_status(const ActorRuntime&,uint64_t id,const BuildingAccess&,uint32_t rights,uint32_t scope,uint64_t revision)const;
    nautilus_error start_job_status(const ActorRuntime&,uint64_t id,const BuildingDefinition&,uint32_t rights)const;
    bool facility_occupied(uint64_t building_id) const;
    void erase_facility(uint64_t building_id);
    void capture_facilities(PlanetProgress& out) const;
    bool restore_facilities(const PlanetProgress& world);
    // 每个设施单工位排队，已完成但未领取任务仍占队列容量；终态保留历史。
    std::map<uint64_t,std::vector<ProductionJob>> production_jobs_;
    std::vector<ProductionJob> production_history_;
    uint64_t next_job_id_=1;
    void init_resources();
    void init_scenery();
    void update_home(double dt);
    friend class ConstructionSystem;
    double distance(Vec3 a,Vec3 b)const{return spatial_system_.distance(a,b);}
    double building_radius(uint32_t kind)const noexcept{return spatial_system_.building_radius(kind);}
    double resource_radius(uint32_t kind)const noexcept{return spatial_system_.resource_radius(kind);}
    void invalidate_obstacles()noexcept{spatial_system_.invalidate_obstacles();}
    void say(uint32_t message){messages_.say(message);}
    const Config& config_;
    const SystemScheduler& scheduler_;
    SpatialSystem& spatial_system_;
    const Planet& planet_;
    ActorRegistry& actors_;
    PlayerAssetsSystem& assets_;
    MessageSink messages_;
    const OrganizationDirectory* organizations_=nullptr;
    uint64_t friendship_=0;
    std::vector<nautilus_bush> bushes_;
    std::vector<nautilus_resource> resources_;
    std::vector<nautilus_scenery> scenery_;
    ConstructionSystem construction_;
    std::vector<size_t> active_bushes_,active_resources_;
    Vec3 rock_{},home_{};
};
}
