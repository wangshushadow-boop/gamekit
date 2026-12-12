#pragma once
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/sphere.hpp"
#include "nautilus/core/system_scheduler.hpp"
#include "nautilus/core/profiler.hpp"
#include "nautilus/spatial/scene_grid.hpp"
#include "gamekit/spatial/spatial_query.hpp"
#include <span>
namespace nautilus {
// 维护派生空间索引与引擎几何接口，不拥有角色、资源或建筑的权威数据。
class SpatialSystem {
public:
    SpatialSystem(const Config& config,const SystemScheduler& scheduler,Profiler& profiler,SceneIndex& cells)
        :config_(config),scheduler_(scheduler),profiler_(profiler),cells_(cells){}
    SceneIndex& cells()noexcept{return cells_;}
    const SceneIndex& cells()const noexcept{return cells_;}
    std::span<const size_t> observers()const noexcept{return observers_;}
    void register_actor(const ActorRuntime& actor,size_t slot);
    void remove_actor(ActorId id);
    void set_query(gamekit::spatial::SpatialQuery query) noexcept{spatial_query_=query;}
    void set_motion(gamekit_surface_motion surface,gamekit_vertical_motion vertical,void* user) noexcept{
        surface_motion_=surface;vertical_motion_=vertical;motion_user_=user;
    }
    void rebuild(const ActorWorld& actors,std::span<const nautilus_bush> bushes,std::span<const nautilus_resource> resources);
    void sync_actors(const ActorWorld& actors);
    void update_actor(const ActorWorld& actors,const ActorRuntime& actor);
    std::vector<size_t> actors_near(Vec3 p,double range,size_t count) const{return nearby(Layer::actor,p,range,count);}
    std::vector<size_t> bushes_near(Vec3 p,double range,size_t count) const{return nearby(Layer::bush,p,range,count);}
    void invalidate_obstacles() noexcept{obstacles_dirty_=true;++obstacle_revision_;}
    uint64_t obstacle_revision()const noexcept{return obstacle_revision_;}
    void refresh_obstacles(std::span<const nautilus_scenery> scenery,std::span<const nautilus_resource> resources,std::span<const nautilus_building> buildings);
    double distance(Vec3 a,Vec3 b)const noexcept{return angular(a,b)*config_.radius;}
    double obstacle_extent()const noexcept{return max_obstacle_radius_;}
    double building_radius(uint32_t kind)const noexcept;
    double resource_radius(uint32_t kind)const noexcept;
    bool clear_footprint(Vec3 p,double radius)const noexcept;
    bool visible(Vec3 from,Vec3 to)const noexcept;
    bool perception_visible(Vec3 from,Vec3 to)const noexcept;
    bool can_approach(Vec3 from,Vec3 goal)const noexcept;
    bool move_pose(Pose& pose,double distance_m,double clearance,bool avoid,bool slide=false,double height=0,std::span<const double> bodies={})const noexcept;
    // 垂直运动与水平运动共用提供者生命周期；错误反馈不污染位姿。
    void move_vertical(ActorRuntime& actor,double dt)const;
private:
    std::vector<size_t> nearby(Layer type,Vec3 p,double range,size_t count)const;
    std::span<const double> local_obstacles(Vec3 from,Vec3 to,double padding,std::vector<double>& scratch,double height=0)const noexcept;
    const Config& config_;
    const SystemScheduler& scheduler_;
    Profiler& profiler_;
    SceneIndex& cells_;
    std::vector<size_t> observers_;
    size_t scenery_count_=0,resource_count_=0;
    bool obstacles_dirty_=true;
    uint64_t obstacle_revision_=0;
    double max_obstacle_radius_=0;
    gamekit::spatial::SpatialQuery spatial_query_{};
    gamekit_surface_motion surface_motion_=nullptr;
    gamekit_vertical_motion vertical_motion_=nullptr;
    void* motion_user_=nullptr;
    std::vector<double> obstacles_;
    std::vector<bool> yard_fences_;
};
}
