#include "nautilus/actor/planet_collision_scene.hpp"
#include "nautilus/actor/action_motion.hpp"
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>

using namespace nautilus;
namespace {
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
constexpr double radius=256.,gravity=10.,body_radius=.32,body_height=1.65;
using Scene=std::unique_ptr<nautilus_motion_scene,decltype(&nautilus_motion_scene_destroy)>;
Scene create(std::span<const nautilus_terrain_sample> samples){
    nautilus_motion_scene* s=nullptr;
    check(nautilus_motion_scene_create(radius,gravity,samples.data(),uint32_t(samples.size()),nullptr,0,nullptr,0,&s)==NAUTILUS_OK,"create scene");
    return Scene(s,nautilus_motion_scene_destroy);
}
Vec3 initial_foot(const PlanetMotionState& s,const PlanetCollisionScene& world){
    return scale(s.pose.p,radius+world.height(s.pose.p)+s.height_m+s.support_offset_m);
}
double dist(Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
Vec3 direction(double x){return place(x,0,radius).p;}
}
int main(){
    std::vector<nautilus_terrain_sample> samples(NAUTILUS_TERRAIN_WIDTH*NAUTILUS_TERRAIN_HEIGHT);
    PlanetCollisionScene authority(radius,samples,32);
    authority.optimize();
    auto prediction=create(samples);
    PlanetMotionState a;a.pose.f={1,0,0};
    nautilus_motion_state b{a.pose.p,a.pose.f,0,0,0,0};
    Vec3 foot{};
    double max_error=0,total_us=0;
    unsigned steps=0;
    std::vector<nautilus_motion_collider> actors;
    auto step=[&](double speed,Vec3 face,uint32_t dodge=0,double elapsed=0,double duration=1.,double distance=0.,
                  bool jump=false,bool air=false,double launch=0.){
        nautilus_motion_input input{};
        input.velocity=scale({1,0,0},speed);input.facing=face;
        input.dodge_command=dodge;input.dodge_direction={1,0,0};
        input.dodge_elapsed_s=elapsed;input.dodge_duration_s=duration;input.dodge_distance_m=distance;
        input.launch_jump=jump;input.air_jump=air;input.jump_speed_mps=launch;
        const double curve[]{0,.3,.9,1.};
        // 权威端按已准入动作构造米制位移，再调用正式场景 Motion Provider。
        if(jump&&(!air||a.air_jump_ready)){a.vertical_speed_mps=launch;a.air_jump_ready=!air;}
        double meters=speed*motion_step_s;
        if(dodge)meters=distance*(dodge_progress(dodge,elapsed+motion_step_s,duration,curve)-dodge_progress(dodge,elapsed,duration,curve));
        else if(dot(face,face)>0)a.pose.f=toward(a.pose.p,face);
        const auto dir=toward(a.pose.p,{1,0,0});
        const auto delta=scale(dir,motion_ground_speed({a.pose.p,dir},meters/motion_step_s,radius,gravity,
            [&](Vec3 p){return authority.height(p);})*motion_step_s);
        authority.step(a,body_radius,body_height,delta,motion_step_s,true,gravity,actors);
        const auto begin=std::chrono::steady_clock::now();
        check(nautilus_motion_scene_step(prediction.get(),&b,body_radius,body_height,&input,curve,4,&foot)==NAUTILUS_OK,"prediction step");
        total_us+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();++steps;
        max_error=std::max(max_error,dist(foot,initial_foot(a,authority)));
        check(max_error<.003&&dist(a.pose.f,b.f)<.001&&std::abs(a.height_m-b.height_m)<.003&&
              std::abs(a.vertical_speed_mps-b.vertical_speed_mps)<.001&&a.air_jump_ready==bool(b.air_jump_ready),"authority/prediction mismatch");
    };
    // 姿态速度和朝向；瞄准与蹲伏使用同一个速度函数。
    for(auto stance:{NAUTILUS_WALK,NAUTILUS_SPRINT,NAUTILUS_CROUCH,NAUTILUS_GUARD})
        for(int i=0;i<8;++i)step(stance_speed(stance,false,4,8,1),{1,0,0});
    step(stance_speed(NAUTILUS_WALK,true,4,8,1),{0,0,-1});
    for(int i=0;i<10;++i)step(0,{0,0,-1});
    const auto before=a.pose.f;
    for(int i=0;i<16;++i)step(0,{},NAUTILUS_STEP_EVADE,i*motion_step_s,.32,.5);
    check(dot(before,a.pose.f)>.99,"dodge changed heading");
    for(int i=0;i<20;++i)step(0,{},NAUTILUS_DODGE_FORWARD,i*motion_step_s,.4,.5);
    step(0,{},0,0,1,0,true,false,jump_launch_speed(false,.8,2.5,5.));
    for(int i=0;i<7;++i)step(0,{});
    check(a.height_m>.1&&a.air_jump_ready,"first jump");
    step(0,{},0,0,1,0,true,true,5.);
    check(!a.air_jump_ready,"air jump not consumed");
    for(int i=0;i<100;++i)step(0,{});
    check(a.height_m==0,"land after double jump");
    // 同一建筑变化；横向墙体阻挡，移除后恢复。
    const double start_x=foot.x;
    const nautilus_motion_obstacle building{direction(start_x+1.5),.4,NAUTILUS_BENCH};
    authority.buildings({&building,1});
    check(nautilus_motion_scene_buildings(prediction.get(),&building,1)==NAUTILUS_OK,"building add");
    for(int i=0;i<50;++i)step(4,{1,0,0});
    check(foot.x<start_x+1.4,"building should block");
    authority.buildings({});
    check(nautilus_motion_scene_buildings(prediction.get(),nullptr,0)==NAUTILUS_OK,"building remove");
    for(int i=0;i<30;++i)step(4,{1,0,0});
    check(foot.x>start_x+1.5,"removed building still blocks");
    // 在线角色同样参与碰撞；离线时从预测与权威碰撞集合移除。
    const auto p=direction(foot.x+1.4);
    actors.push_back({scale(p,radius),p,.32,1.65});
    check(nautilus_motion_scene_actors(prediction.get(),actors.data(),1)==NAUTILUS_OK,"actor add");
    const auto start=foot.x;
    for(int i=0;i<40;++i)step(4,{1,0,0});
    check(foot.x<start+1.3,"actor should block");
    actors.clear();
    check(nautilus_motion_scene_actors(prediction.get(),nullptr,0)==NAUTILUS_OK,"actor remove");
    for(int i=0;i<25;++i)step(4,{1,0,0});
    check(foot.x>start+1.4,"offline actor still blocks");
    std::cout<<"C ABI motion max error "<<max_error<<" m, mean step "<<total_us/steps<<" us, "<<steps<<" samples\n";
}
