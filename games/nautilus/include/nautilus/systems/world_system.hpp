#pragma once
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/construction_system.hpp"
#include "nautilus/systems/player_assets_system.hpp"
#include "nautilus/planet.hpp"
#include "nautilus/game_rules.hpp"
#include <map>
#include "nautilus/universe_types.hpp"
namespace nautilus {
// 星球内资源、植物、家园与探索状态的唯一权威；空间索引由 SpatialSystem 维护。
class WorldSystem {
public:
    WorldSystem(const Config& config,const SystemScheduler& scheduler,SpatialSystem& spatial,
        const Planet& planet,ActorRegistry& actors,PlayerAssetsSystem& assets,MessageSink messages={})
        :config_(config),scheduler_(scheduler),spatial_system_(spatial),planet_(planet),actors_(actors),assets_(assets),messages_(messages){}
    void initialize();
    void set_owner(uint64_t owner) noexcept { owner_id_=owner; }
    void set_facility_access(FacilityAccess access)noexcept{facility_access_=access;}
    bool may_manage(const ActorRuntime& actor)const noexcept{
        return GameRules::may_use_facility(facility_access_,owner_id_,actor.controller.player_id);
    }
    bool near_shop(const ActorRuntime& actor)const{return distance(actor.pose.p,home_)<=config_.shop_reach;}
    nautilus_error facility_action(const ActorRuntime& player,uint64_t building_id,uint32_t operation,uint64_t item_id,uint32_t quantity);
    nautilus_error facility_state(const ActorRuntime& player,uint64_t building_id,nautilus_facility_state& out) const;
    nautilus_error warehouse_items(const ActorRuntime& player,uint64_t building_id,std::vector<nautilus_player_item>& out) const;
    void interact(const ActorRuntime& player);
    void plant(const ActorRuntime& player);
    uint32_t craft(const ActorRuntime& player,uint32_t kind);
    bool preview_building(const ActorRuntime& player,uint32_t kind,double rotation_rad,nautilus_building& out) const;
    uint32_t place_building(const ActorRuntime& player,uint32_t kind,double rotation_rad=0.);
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
    // 暂留 C 阶段的设施权限策略；所有权由目录提供，而非首位进入者。
    uint64_t owner_id_=0;
    FacilityAccess facility_access_=FacilityAccess::owner;
    const nautilus_building* reachable_facility(const ActorRuntime& player,uint64_t building_id) const;
    bool facility_occupied(uint64_t building_id) const;
    void erase_facility(uint64_t building_id);
    void capture_facilities(PlanetProgress& out) const;
    bool restore_facilities(const PlanetProgress& world);
    // 农田和丹炉独立计时；完成后保留截止时间，直到成功收取产物。
    std::map<uint64_t,uint64_t> facility_deadlines_;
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
    uint64_t friendship_=0;
    std::vector<nautilus_bush> bushes_;
    std::vector<nautilus_resource> resources_;
    std::vector<nautilus_scenery> scenery_;
    ConstructionSystem construction_;
    std::vector<size_t> active_bushes_,active_resources_;
    Vec3 rock_{},home_{};
};
}
