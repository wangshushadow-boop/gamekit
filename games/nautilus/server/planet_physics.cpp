#include "nautilus/ecs/world/surface_scene.hpp"
#include "nautilus/surface/planet_collision_scene.hpp"

namespace nautilus {
void SurfaceScene::enable_planet_physics(){
    const auto capacity=std::max(actors_.size()+1,physics_actor_capacity_*2);
    movement_system_.set_player_motion(ground_motion(terrain(),capacity));
    physics_actor_capacity_=capacity;
    if(!physics_scene_revision_)++physics_scene_revision_;
}
MovementSystem::PlayerMotion SurfaceScene::ground_motion(std::span<const nautilus_terrain_sample> samples,size_t capacity){
    auto scene=std::make_shared<PlanetCollisionScene>(config_.radius,samples,
        static_cast<uint32_t>(scenery().size()+resources().size()+ConstructionSystem::max_buildings+
                              capacity+home_floor.size()+1));
    for(const auto& s:scenery())scene->add_scenery({s.p,s.radius_m,s.kind,0});
    for(const auto& r:resources())scene->add_resource({r.p,spatial_system_.resource_radius(r.kind),r.kind,r.id});
    scene->optimize();
    return [this,scene,revision=UINT64_MAX](ActorRuntime& actor,BodyProfile body,Vec3 delta,
            double dt,std::span<const MovementSystem::Collider> nearby) mutable {
        if(revision!=spatial_system_.obstacle_revision()){
            std::vector<nautilus_motion_obstacle> rows;
            for(const auto& b:buildings())rows.push_back({b.p,spatial_system_.building_radius(b.kind),b.kind,b.id});
            scene->buildings(rows);
            revision=spatial_system_.obstacle_revision();
        }
        return scene->step(actor,actor.jump_motion.air_jump_ready_,body.radius,body.height,delta,dt,
                    true,config_.gravity,nearby);
    };
}
}
