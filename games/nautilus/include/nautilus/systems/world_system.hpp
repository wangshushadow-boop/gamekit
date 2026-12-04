#pragma once
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/player_assets_system.hpp"
#include "nautilus/planet.hpp"
#include "nautilus/universe_types.hpp"
namespace nautilus {
// 星球内资源、植物、家园与探索状态的唯一权威；空间索引由 SpatialSystem 维护。
class WorldSystem {
public:
    WorldSystem(const Config& config,const SystemScheduler& scheduler,SpatialSystem& spatial,
        const Planet& planet,ActorRegistry& actors,PlayerAssetsSystem& assets,MessageSink messages={})
        :config_(config),scheduler_(scheduler),spatial_system_(spatial),planet_(planet),actors_(actors),assets_(assets),messages_(messages){}
    void initialize();
    void interact();
    void plant();
    void gather(uint32_t kind);
    void craft(uint32_t kind);
    void place_building(uint32_t kind);
    void remove_building();
    bool can_gather_resource(const nautilus_resource& resource)const;
    void collect_resource(nautilus_resource& resource);
    void rebuild_spatial();
    void refresh_obstacles(){spatial_system_.refresh_obstacles(scenery_,resources_,buildings_);}
    void advance_cooldowns(double dt,double growth);
    void update_ecology();
    bool water_at(Vec3 p)const;
    bool near_shop()const{return distance(actors_[0].pose.p,home_)<=config_.shop_reach;}
    Vec3 rock()const noexcept{return rock_;}
    Vec3 home()const noexcept{return home_;}
    uint64_t friendship()const noexcept{return friendship_;}
    uint32_t collection_mask()const noexcept{return collection_mask_;}
    const auto& bushes()const noexcept{return bushes_;}
    const auto& resources()const noexcept{return resources_;}
    const auto& scenery()const noexcept{return scenery_;}
    const auto& buildings()const noexcept{return buildings_;}
    // 战斗执行器借用稳定的容器对象；采集写入仍走 collect_resource。
    std::vector<nautilus_resource>& combat_resources()noexcept{return resources_;}
    nautilus_home_state home_state(uint64_t player_id,uint64_t planet_id,double day_fraction)const;
    nautilus_planet_state planet_state(uint32_t weather)const;
    void capture(PlanetProgress& out)const;
    bool validate_progress(const PlanetProgress& world)const;
    bool restore_progress(const PlanetProgress& world,uint32_t collection_mask);
private:
    void init_resources();
    void init_scenery();
    void update_home(double dt);
    bool can_place(Vec3 p,uint32_t kind)const;
    bool restore_buildings(const PlanetProgress& world);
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
    uint64_t friendship_=0,next_building_id_=1;
    uint32_t collection_mask_=0;
    std::vector<nautilus_bush> bushes_;
    std::vector<nautilus_resource> resources_;
    std::vector<nautilus_scenery> scenery_;
    std::vector<nautilus_building> buildings_;
    std::vector<size_t> active_bushes_,active_resources_;
    Vec3 rock_{},home_{};
};
}
