#include "gamekit/physics/world.hpp"
#include "nautilus/nautilus_game.hpp"
#include "nautilus/planet_geometry.hpp"

namespace nautilus {
namespace {
namespace physics=gamekit::physics;
physics::Vector vector(Vec3 v){return {v.x,v.y,v.z};}
struct Scene {
    explicit Scene(size_t capacity):world(static_cast<uint32_t>(capacity)){}
    physics::World world;
    std::vector<uint32_t> buildings;
    uint64_t revision=UINT64_MAX;
};
}

void Game::enable_planet_physics(){
    // 地形、住宅与摆件使用当前 Game 的实例数据，复用客户端的网格拓扑。
    const auto capacity=std::max(actors_.size()+1,physics_actor_capacity_*2);
    auto scene=std::make_shared<Scene>(scenery().size()+resources().size()+ConstructionSystem::max_buildings+
                                       capacity+home_floor.size()+1);
    std::vector<physics::Vector> vertices;
    std::vector<physics::Triangle> faces;
    auto samples=terrain();
    for(unsigned y=0;y<NAUTILUS_TERRAIN_HEIGHT;++y)for(unsigned x=0;x<NAUTILUS_TERRAIN_WIDTH;++x){
        const double height=samples[y*NAUTILUS_TERRAIN_WIDTH+x].height_m;
        vertices.push_back(vector(scale(terrain_direction(x,y),config_.radius+height)));
    }
    terrain_triangles([&](unsigned a,unsigned b,unsigned c){faces.push_back({a,b,c});});
    scene->world.add_mesh(vertices,faces);
    const double angle=home_distance_m/config_.radius;
    const Vec3 home_up{0,std::cos(angle),-std::sin(angle)},home_z{0,std::sin(angle),std::cos(angle)};
    for(auto block:home_floor){
        const auto center=add(add(scale(home_up,config_.radius+block.center.y),scale(home_z,block.center.z)),{block.center.x,0,0});
        scene->world.add_box(vector(center),vector(home_up),vector(scale(block.size,.5)));
    }
    auto obstacle=[this,scene](Vec3 p,double r,double h){
        return scene->world.add_cylinder(vector(scale(p,config_.radius+planet_.height(p))),vector(p),r,h);
    };
    for(const auto& s:scenery())obstacle(s.p,s.radius_m,scenery_height(s));
    for(const auto& r:resources()){
        const auto radius=spatial_system_.resource_radius(r.kind);
        obstacle(r.p,radius,r.kind==NAUTILUS_WOOD?3.:2*radius);
    }
    scene->world.optimize();
    movement_system_.set_player_motion([this,scene,obstacle](ActorRuntime& actor,BodyProfile body,Vec3 delta,
            double dt,bool integrate_gravity,std::span<const MovementSystem::Collider> nearby){
        if(scene->revision!=spatial_system_.obstacle_revision()){
            for(auto id:scene->buildings)scene->world.remove(id);
            scene->buildings.clear();
            for(const auto& b:buildings()){
                const double r=spatial_system_.building_radius(b.kind);
                scene->buildings.push_back(obstacle(b.p,r,2*r));
            }
            scene->revision=spatial_system_.obstacle_revision();
        }
        // 其他角色仍由各自的移动器驱动，本次扫掠采用其最新位置。
        std::vector<uint32_t> bodies;
        for(auto other:nearby)bodies.push_back(scene->world.add_cylinder(vector(other.base),vector(other.up),other.radius,other.height));
        const auto up=actor.pose.p;
        const double ground=config_.radius+planet_.height(up)+actor.support_offset_m;
        // 支撑面承担静止角色的重力，防止在可行走斜坡上每步被推向坡底。
        const bool on_ground=actor.height_==0&&actor.vertical_speed_==0;
        const double speed=integrate_gravity&&!on_ground?actor.vertical_speed_-config_.gravity*dt:0.;
        const auto velocity=add(scale(delta,1./dt),scale(up,speed));
        auto result=scene->world.move(vector(scale(up,ground+actor.height_)),vector(up),body.radius,body.height,
                                      vector(velocity),dt,actor.height_==0&&actor.vertical_speed_<=0);
        for(auto id:bodies)scene->world.remove(id);
        Vec3 foot{result.foot.x,result.foot.y,result.foot.z};
        const double radial=std::sqrt(dot(foot,foot));
        actor.pose.p=scale(foot,1./radial);
        actor.pose.f=transport_tangent(up,actor.pose.p,actor.pose.f);
        const double elevation=radial-config_.radius-planet_.height(actor.pose.p);
        if(result.grounded&&speed<=0&&actor.vertical_speed_<=0){
            actor.height_=actor.vertical_speed_=0;
            actor.support_offset_m=elevation;
            actor.control->air_jump_ready_=false;
        }else{
            if(integrate_gravity)actor.vertical_speed_=result.hit_ceiling&&speed>0?0.:speed;
            actor.height_=std::max(1e-5,elevation-actor.support_offset_m);
            actor.support_offset_m=elevation-actor.height_;
        }
    });
    physics_actor_capacity_=capacity;
}
}
