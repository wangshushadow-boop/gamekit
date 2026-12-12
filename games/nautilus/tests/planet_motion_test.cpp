#include "nautilus/surface/motion_state.hpp"
#include "nautilus/surface/planet_motion.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace nautilus;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
constexpr double radius=256.,dt=motion_step_s;
struct PlanetMotionState : MotionBodyState, gamekit::movement::JumpMotionState {};
void scene(gamekit::physics::World& world){
    // 只验证相同局部场景下的共享步进；正式星球几何和弱网另行验收。
    world.add_box({0,radius-.5,0},{0,1,0},{8,.5,8});
    world.optimize();
}
bool step(gamekit::physics::World& world,PlanetMotionState& state,Vec3 delta){
    return step_planet_motion(world,state,state.air_jump_ready_,.32,1.8,delta,dt,true,radius,10.,[](Vec3){return 0.;});
}
Vec3 foot(const PlanetMotionState& s){return scale(s.pose.p,radius+surface_height(s)+surface_support_offset(s));}
double error(const PlanetMotionState& a,const PlanetMotionState& b){
    const auto x=foot(a),y=foot(b);
    return std::hypot(x.x-y.x,x.y-y.y,x.z-y.z);
}
void same(const PlanetMotionState& a,const PlanetMotionState& b){
    auto near=[](double x,double y){return std::abs(x-y)<1e-5;};
    auto vector=[&](Vec3 x,Vec3 y){return near(x.x,y.x)&&near(x.y,y.y)&&near(x.z,y.z);};
    check(error(a,b)<1e-4&&vector(a.pose.f,b.pose.f)&&near(surface_height(a),surface_height(b))&&
          near(surface_vertical_speed(a),surface_vertical_speed(b))&&near(surface_support_offset(a),surface_support_offset(b))&&
          a.air_jump_ready_==b.air_jump_ready_,"independent world motion mismatch");
}
}
int main(){
    auto server=gamekit::physics::make_world({16}),client=gamekit::physics::make_world({16});
    auto& authority=*server;auto& prediction=*client;
    scene(authority);scene(prediction);
    PlanetMotionState a,b;sync_surface_motion(a);sync_surface_motion(b);
    a.pose.f=b.pose.f={1,0,0};
    double max_error=0.;
    for(int i=0;i<30;++i){
        step(authority,a,scale(a.pose.f,.03));
        step(prediction,b,scale(b.pose.f,.03));
        same(a,b);max_error=std::max(max_error,error(a,b));
    }
    check(a.pose.p.x>0.,"character did not advance");
    // 直接给定已准入的起跳状态，不冒充蓄力或二段跳准入测试。
    surface_vertical_speed(a)=surface_vertical_speed(b)=4.;sync_surface_motion(a);sync_surface_motion(b);
    a.air_jump_ready_=b.air_jump_ready_=true;
    double peak=0.;
    for(int i=0;i<90;++i){
        step(authority,a,{});step(prediction,b,{});same(a,b);
        peak=std::max(peak,surface_height(a));
        max_error=std::max(max_error,error(a,b));
    }
    check(peak>.15,"character did not rise");
    check(surface_height(a)==0.&&!a.air_jump_ready_,"landing did not reset jump state");
    const auto saved=a;
    check(step(prediction,b,scale(b.pose.f,.03)),"free step must report progress");
    same(a,saved);
    check(b.pose.p.x>a.pose.p.x,"prediction did not move independently");
    // 撞上实心墙后，横向输入返回受阻，原地垂直步进仍成功。
    prediction.add_box({2,radius+1,0},{0,1,0},{.2,2,2});
    for(int i=0;i<80;++i)step(prediction,b,{.03,0,0});
    check(!step(prediction,b,{.03,0,0}),"blocked step reported progress");
    check(step(prediction,b,{}),"stationary step must succeed");
    std::cout<<"independent scene max position error "<<max_error<<" m; jump peak "<<peak<<" m\n";
}
