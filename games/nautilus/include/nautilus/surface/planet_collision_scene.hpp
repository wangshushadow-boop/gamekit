#pragma once
#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/surface/planet_motion.hpp"
#include "nautilus/actor/world_query.hpp"
#include "nautilus/planet_geometry.hpp"
#include <span>
#include <stdexcept>
#include <vector>
#include <tuple>

namespace nautilus {
// 场景只持有几何和独立物理世界；两端使用相同的地表、住宅、障碍形状构建。
class PlanetCollisionScene {
public:
    PlanetCollisionScene(double radius,std::span<const nautilus_terrain_sample> terrain,uint32_t capacity)
        :radius_(radius),terrain_(terrain.begin(),terrain.end()),world(gamekit::physics::make_world({capacity})){
        if(terrain_.size()!=NAUTILUS_TERRAIN_WIDTH*NAUTILUS_TERRAIN_HEIGHT)throw std::invalid_argument("terrain size");
        std::vector<gamekit::physics::Vector> vertices;
        std::vector<gamekit::physics::Triangle> faces;
        for(unsigned y=0;y<NAUTILUS_TERRAIN_HEIGHT;++y)for(unsigned x=0;x<NAUTILUS_TERRAIN_WIDTH;++x)
            vertices.push_back(vector(scale(terrain_direction(x,y),radius_+terrain_[y*NAUTILUS_TERRAIN_WIDTH+x].height_m)));
        terrain_triangles([&](unsigned a,unsigned b,unsigned c){faces.push_back({a,b,c});});
        world->add_mesh(vertices,faces);
        const double angle=home_distance_m/radius_;
        const Vec3 up{0,std::cos(angle),-std::sin(angle)},z{0,std::sin(angle),std::cos(angle)};
        for(auto block:home_floor){
            const auto h=scale(up,radius_+block.center.y),d=scale(z,block.center.z);
            const Vec3 center{h.x+d.x+block.center.x,h.y+d.y,h.z+d.z};
            world->add_box(vector(center),vector(up),vector(scale(block.size,.5)));
        }
    }
    double height(Vec3 p)const noexcept{return terrain_height(terrain_,radius_,p);}
    uint32_t surface(Vec3 p)const noexcept{return terrain_surface(terrain_,p);}
    bool visible(Vec3 from,Vec3 to)const noexcept{
        const auto blocked=[&](const auto& shapes){
            for(const auto& row:shapes){
                const auto p=scale(row.up,radius_);
                const std::array<double,4> sphere{p.x,p.y,p.z,row.radius};
                if(surface_segment_blocked(scale(from,radius_),scale(to,radius_),sphere,radius_,0,false))return true;
            }
            return false;
        };
        return !blocked(static_shapes_)&&!blocked(building_shapes_);
    }
    void trace_static(WorldRayTrace& ray,Vec3 origin,Vec3 direction)const{
        const auto trace=[&](const auto& shapes){
            for(const auto& row:shapes)ray.obstacle(scale(row.up,radius_+height(row.up)),row.up,row.radius,row.height);
        };
        trace(static_shapes_);trace(building_shapes_);
        ray.terrain(ray_terrain_distance(origin,direction,ray.contact().distance,radius_,[this](Vec3 up){return height(up);}));
    }
    void add_scenery(const nautilus_motion_obstacle& row){
        const auto h=scenery_height({row.p,row.radius,row.kind,0});
        static_shapes_.push_back({row.p,row.radius,h});add(row.p,row.radius,h);
    }
    void add_resource(const nautilus_motion_obstacle& row){
        const auto h=resource_height(row.kind,row.radius);
        static_shapes_.push_back({row.p,row.radius,h});add(row.p,row.radius,h);
    }
    void buildings(std::span<const nautilus_motion_obstacle> rows){
        // 相同建筑快照不重复创建物理体。
        const auto equal=[](const auto& a,const auto& b){
            return a.p.x==b.p.x&&a.p.y==b.p.y&&a.p.z==b.p.z&&a.radius==b.radius&&a.kind==b.kind;
        };
        if(rows.size()==building_rows_.size()&&std::equal(rows.begin(),rows.end(),building_rows_.begin(),equal))return;
        for(auto id:building_ids_)world->remove(id);
        building_ids_.clear();building_rows_.clear();building_shapes_.clear();
        for(const auto& row:rows){const auto h=building_height(row.radius);building_shapes_.push_back({row.p,row.radius,h});building_ids_.push_back(add(row.p,row.radius,h));}
        building_rows_.assign(rows.begin(),rows.end());
    }
    bool step(MotionBodyState& state,bool& air_jump_ready,double body_radius,double body_height,Vec3 delta,double dt,
              bool integrate_gravity,double gravity,std::span<const nautilus_motion_collider> actors){
        // 临时角色碰撞体的生命周期仅限本次扫掠，绝不加入权威角色状态。
        struct TemporaryBodies {
            gamekit::physics::World& world;
            std::vector<uint32_t> ids;
            ~TemporaryBodies(){for(auto id:ids)world.remove(id);}
        } bodies{*world,{}};
        // 两端在同一窄相邻域筛选并排序，服务端空间哈希只负责宽相候选。
        nearby_.clear();
        for(const auto& a:actors){
            if(a.mode==NAUTILUS_REST)continue;
            const Vec3 offset{a.up.x-state.pose.p.x,a.up.y-state.pose.p.y,a.up.z-state.pose.p.z};
            const double reach=std::sqrt(dot(delta,delta))+body_radius+a.radius+.5;
            if(dot(offset,offset)*radius_*radius_<=reach*reach)nearby_.push_back(a);
        }
        auto key=[](const auto& a){return std::tuple{a.base.x,a.base.y,a.base.z,a.up.x,a.up.y,a.up.z,a.radius,a.height};};
        std::sort(nearby_.begin(),nearby_.end(),[&](const auto& a,const auto& b){return key(a)<key(b);});
        bodies.ids.reserve(nearby_.size());
        for(const auto& a:nearby_)bodies.ids.push_back(add_cylinder(a.base,a.up,a.radius,a.height));
        return step_planet_motion(*world,state,air_jump_ready,body_radius,body_height,delta,dt,integrate_gravity,radius_,gravity,
                          [this](Vec3 up){return height(up);});
    }
    void optimize(){world->optimize();insertions_=0;}
private:
    struct Shape {Vec3 up;double radius,height;};
    std::vector<Shape> static_shapes_,building_shapes_;
    static gamekit::physics::Vector vector(Vec3 p){return {p.x,p.y,p.z};}
    // 地表只调用 CharacterVirtual 扫掠，没有 PhysicsSystem::Update 自动维护宽相树。
    // 单独插入的临时体被移除后仍可能留下内部节点，定期重建并回收旧树。
    // 同一预算覆盖场景初始化、建筑刷新和密集角色扫掠，避免单次大批量也撑满树。
    unsigned insertions_=0;
    uint32_t add_cylinder(Vec3 base,Vec3 up,double r,double h){
        if(insertions_>=64)optimize();
        ++insertions_;
        return world->add_cylinder(vector(base),vector(up),r,h);
    }
    uint32_t add(Vec3 p,double r,double h){return add_cylinder(scale(p,radius_+height(p)),p,r,h);}
    double radius_;
    std::vector<nautilus_terrain_sample> terrain_;
    std::unique_ptr<gamekit::physics::World> world;
    std::vector<nautilus_motion_collider> nearby_;
    std::vector<uint32_t> building_ids_;
    std::vector<nautilus_motion_obstacle> building_rows_;
};
}
