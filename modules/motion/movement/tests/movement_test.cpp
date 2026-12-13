#include "gamekit/movement/curve.hpp"
#include "gamekit/movement/motion.hpp"
#include <cmath>
#include <limits>
#include <numbers>

using namespace gamekit::movement;
bool close_to(double a,double b){return std::abs(a-b)<1e-9;}

int main(){
    const auto first=step_distance(3,.3,.1);
    const auto last=step_distance(3-first.distance_m,.3-first.seconds,.4);
    if(!close_to(first.distance_m,1)||!close_to(last.distance_m,2)||!close_to(last.seconds,.2))return 1;
    if(step_distance(3,.3,-1).seconds!=0||step_distance(3,0,.1).distance_m!=0)return 2;
    if(displacement({1,0,0},10,.2,.75).x!=.75||displacement({0,0,1},-2,.5).z!=-1)return 3;

    const double samples[]={0,.25,1};
    if(curve_progress(Curve::sampled,.75,1,samples)!=.625||
       curve_progress(Curve::smooth,.5,1)!=.5||curve_progress(Curve::linear,2,1)!=1)return 4;

    const auto axis=integrate(4,-10,.2);
    if(!close_to(axis.delta,.6)||axis.velocity!=2)return 5;
    const auto free=integrate(Vec3{2,-1,3},{},.5);
    if(free.delta.x!=1||free.delta.y!=-.5||free.delta.z!=1.5)return 6;
    const auto accelerated=integrate(Vec3{1,0,4},{0,2,-10},.2);
    if(!close_to(accelerated.delta.y,.04)||!close_to(accelerated.delta.z,axis.delta)||
       accelerated.velocity.z!=axis.velocity)return 7;
    const auto idle=integrate(2,3,std::numeric_limits<double>::quiet_NaN());
    if(idle.delta!=0||idle.velocity!=2)return 8;

    const auto tangent=project_on_plane({3,4,5},{1,0,0});
    if(tangent.x!=0||tangent.y!=4||tangent.z!=5)return 9;
    const auto turned=rotate_about_axis({1,0,2},{0,0,1},std::numbers::pi/2);
    if(!close_to(turned.x,0)||!close_to(turned.y,1)||!close_to(turned.z,2))return 10;

    // 恒加速度积分切分时间后，累计位移和末速度应保持一致。
    const auto half=integrate(4,-10,.1);
    const auto rest=integrate(half.velocity,-10,.1);
    if(!close_to(half.delta+rest.delta,axis.delta)||!close_to(rest.velocity,axis.velocity))return 11;
    for(double dt:{0.,-1.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
        const auto step=step_distance(-2,1,dt);
        const auto still=integrate(Vec3{1,2,3},{4,5,6},dt);
        if(step.seconds!=0||step.distance_m!=0||still.delta.z!=0||still.velocity.z!=3)return 12;
        if(displacement({1,0,0},4,dt).x!=0)return 13;
    }
    if(displacement({0,1,0},-20,.25,2).y!=-2||step_distance(-5,.2,1).distance_m!=-5)return 14;
    const double constant[]={.75};
    if(curve_progress(Curve::sampled,1,1,constant)!=.75||curve_progress(Curve::sampled,1,1)!=0||
       curve_progress(Curve::sampled,-1,1,samples)!=0||curve_progress(Curve::sampled,2,1,samples)!=1)return 15;

    // 宿主沿用上一步的末速度，下一步直接采用新的重力。非法加速度不推进任何轴。
    const double invalid=std::numeric_limits<double>::quiet_NaN();
    const auto paused=integrate(axis.velocity,invalid,.5);
    const auto resumed=integrate(paused.velocity,-2,.5);
    if(paused.delta!=0||paused.velocity!=axis.velocity||resumed.delta!=.75||resumed.velocity!=1)return 16;
    const auto stopped=integrate(Vec3{1,2,3},{4,invalid,6},.5);
    if(stopped.delta.x!=0||stopped.delta.y!=0||stopped.delta.z!=0||
       stopped.velocity.x!=1||stopped.velocity.y!=2||stopped.velocity.z!=3)return 17;
    if(displacement({1,0,0},4,.5,1).x!=1||displacement({1,0,0},4,.5,invalid).x!=0||
       displacement({1,0,0},4,.5,3).x!=2)return 18;
    if(curve_progress(Curve::linear,.5,1)!=.5||curve_progress(Curve::linear,.5,invalid)!=0||
       curve_progress(Curve::linear,.5,2)!=.25)return 19;
}
