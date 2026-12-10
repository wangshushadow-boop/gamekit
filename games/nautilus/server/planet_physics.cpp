#include "nautilus/nautilus_game.hpp"
#include "nautilus/actor/planet_collision_scene.hpp"

namespace nautilus {
void Game::enable_planet_physics(){
    const auto capacity=std::max(actors_.size()+1,physics_actor_capacity_*2);
    auto scene=std::make_shared<PlanetCollisionScene>(config_.radius,terrain(),
        static_cast<uint32_t>(scenery().size()+resources().size()+ConstructionSystem::max_buildings+
                              capacity+home_floor.size()+1));
    for(const auto& s:scenery())scene->add_scenery({s.p,s.radius_m,s.kind});
    for(const auto& r:resources())scene->add_resource({r.p,spatial_system_.resource_radius(r.kind),r.kind});
    scene->optimize();
    movement_system_.set_player_motion([this,scene,revision=UINT64_MAX](ActorRuntime& actor,BodyProfile body,Vec3 delta,
            double dt,bool integrate_gravity,std::span<const MovementSystem::Collider> nearby) mutable {
        if(revision!=spatial_system_.obstacle_revision()){
            std::vector<nautilus_motion_obstacle> rows;
            for(const auto& b:buildings())rows.push_back({b.p,spatial_system_.building_radius(b.kind),b.kind});
            scene->buildings(rows);
            revision=spatial_system_.obstacle_revision();
        }
        scene->step(actor,actor.control->air_jump_ready_,body.radius,body.height,delta,dt,
                    integrate_gravity,config_.gravity,nearby);
    });
    physics_actor_capacity_=capacity;
    if(!physics_scene_revision_)++physics_scene_revision_;
}
}
