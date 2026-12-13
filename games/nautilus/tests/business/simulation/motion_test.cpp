#include "nautilus/business/simulation/motion.hpp"
#include "nautilus/ecs/systems/movement_system.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace nautilus;
using namespace nautilus::business::simulation::motion;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    const auto config=load_game_config(root);
    SystemScheduler scheduler;
    Profiler profiler;
    SceneIndex cells(SphericalSpace{config.radius},scheduler.config().cell_m);
    SpatialSystem spatial(config,scheduler,profiler,cells);
    ActorWorld actors;
    CHECK(actors.append(ActorRuntime(1)));
    auto& actor=actors[0];
    reset_surface_motion(actor);
    spatial.rebuild(actors,{},{});
    spatial.refresh_obstacles({},{},{});
    const auto initial=surface_view(actor,0);
    CHECK(initial.frame==SceneKind::surface&&initial.support.contact==MotionContact::supported);

    // 非径向分量损坏时，同步回退起跳、支撑和自动位移，索引不得提前发布。
    const MotionStep jump{{0,0,-.1},false,false,true,Vec3{0,config.jump_speed,0}};
    const CollisionFacts invalid{nullptr,
        [](void*,ActorRuntime& a,const MotionStep&,double){
            CHECK(a.detached()&&surface_vertical_speed(a)>0);
            advance(a.pose,.1);
            a.jump_motion.air_jump_ready_=true;
            a.autonomous_motion.distance_m=2;
            a.frame_velocity_mps.z=std::numeric_limits<double>::quiet_NaN();
            return true;
        },
        [](void*,const ActorRuntime&){CHECK(false);}
    };
    CHECK(submit_motion(actor,jump,motion_step_s,invalid)==MotionResult::rejected);
    CHECK(actor.supported()&&actor.pose.p.y==initial.pose.p.y&&actor.frame_velocity_mps.z==0);
    CHECK(!actor.jump_motion.air_jump_ready_&&actor.autonomous_motion.distance_m==0);

    // 受阻时仍保留实际落点。预测只更新自己的副本。
    const CollisionFacts blocked{&cells,
        [](void*,ActorRuntime& a,const MotionStep&,double){advance(a.pose,.01);return false;},
        [](void* user,const ActorRuntime& a){static_cast<SceneIndex*>(user)->put(a.id,a.pose.p,Layer::actor,0);}
    };
    ActorRuntime predicted(actor.id);
    reset_surface_motion(predicted);
    CHECK(submit_motion(predicted,jump,motion_step_s,{nullptr,blocked.resolve})==MotionResult::blocked);
    CHECK(cells.find(actor.id)->position.y==initial.pose.p.y&&actor.pose.p.y==initial.pose.p.y);
    CHECK(submit_motion(actor,jump,motion_step_s,blocked)==MotionResult::blocked);
    CHECK(cells.find(actor.id)->position.z==predicted.pose.p.z&&actor.pose.p.z==predicted.pose.p.z);
    CHECK(actor.pose.p.z!=initial.pose.p.z);

    // 真实参考移动器每步只施加一次重力，地表索引随位姿推进。
    Planet planet(load_planet_types(root).at(1),42,config.radius);
    gamekit::character::CharacterManager characters;
    MovementSystem movement(config,spatial,actors,characters,planet);
    const auto port=movement.simulation_port();
    CHECK(port.submit(port.user,actor,{scale(actor.pose.f,.1)},motion_step_s)==MotionResult::moved);
    const auto after=surface_view(actor,2);
    CHECK(after.tick==2&&after.support.contact==MotionContact::detached);
    CHECK(std::abs(after.frame_velocity_mps.y-config.jump_speed+config.gravity*motion_step_s)<1e-8);
    CHECK(after.frame_offset_m.y>0&&after.pose.p.z!=predicted.pose.p.z);
    CHECK(cells.find(actor.id)->position.z==after.pose.p.z);
}
