#pragma once
#include "gamekit/spatial/types.h"
#include "segment_query.hpp"
#include <algorithm>
#include <cmath>

namespace gamekit::godot_adapter {
// 球面局部运动执行器。Godot Vector3 / Geometry3D 计算实际运动；
// 业务仅下发期望步长和方向。使用既有球面足迹，不引入第二套场景碰撞体。
namespace surface_detail {
using godot::Vector3;
struct Pose { Vector3 p,f; };
inline void turn(Pose& pose,double angle){
    pose.f=(pose.f*std::cos(angle)+pose.f.cross(pose.p)*std::sin(angle)).normalized();
}
inline void advance(Pose& pose,double angle){
    const auto old=pose;
    pose.p=(old.p*std::cos(angle)+old.f*std::sin(angle)).normalized();
    pose.f=(old.f*std::cos(angle)-old.p*std::sin(angle)).normalized();
}
inline bool clear(Pose a,Pose b,const gamekit_surface_motion_request& q,const double* shapes,uint32_t count){
    const auto from=a.p*q.radius_m,to=b.p*q.radius_m;
    const double segment[]={from.x,from.y,from.z,to.x,to.y,to.z};
    return segment_query(nullptr,segment,shapes,count,q.radius_m,q.clearance_m,1)==0;
}
inline bool slide(Pose pose,Pose& next,double step,const gamekit_surface_motion_request& q,const double* shapes,uint32_t count){
    for(uint32_t i=0;i<count;++i){
        const auto* s=shapes+4*i;
        const Vector3 center(s[0]/q.radius_m,s[1]/q.radius_m,s[2]/q.radius_m);
        const auto reach=(s[3]+q.clearance_m+std::abs(step))/q.radius_m;
        if(pose.p.distance_squared_to(center)>reach*reach||clear(pose,next,q,s,1))continue;
        auto inward=(center-pose.p*center.dot(pose.p)).normalized();
        if(inward.length_squared()<.5)return false;
        Pose tangent{pose.p,inward};turn(tangent,1.5707963267948966);
        const double side=pose.f.dot(tangent.f);
        if(std::abs(side)<1e-6)return false;
        const double heading=std::atan2(-pose.f.dot(inward),side);
        advance(tangent,step*side/q.radius_m);
        if(!clear(pose,tangent,q,shapes,count))return false;
        turn(tangent,heading);next=tangent;return true;
    }
    return false;
}
}
inline int32_t surface_motion(void*,const gamekit_surface_motion_request* request,const double* shapes,uint32_t count,
    gamekit_surface_motion_result* result){
    using namespace surface_detail;
    if(!request||!result||(!shapes&&count))return -1;
    const auto& q=*request;
    if(!std::isfinite(q.distance_m)||!std::isfinite(q.radius_m)||!std::isfinite(q.clearance_m)||
        q.radius_m<=0||q.clearance_m<=0)return -1;
    Pose pose{Vector3(q.p[0],q.p[1],q.p[2]).normalized(),Vector3(q.f[0],q.f[1],q.f[2]).normalized()};
    double remaining=q.distance_m;
    const double max_step=std::min(.08,q.clearance_m*.5);
    while(std::abs(remaining)>1e-9){
        const double step=std::clamp(remaining,-max_step,max_step);
        Pose next=pose;advance(next,step/q.radius_m);
        const bool direct=clear(pose,next,q,shapes,count);
        if(q.avoid&&step>0){
            const double look=std::max(step,q.clearance_m*2);
            Pose probe=pose;advance(probe,look/q.radius_m);
            if(!direct||!clear(pose,probe,q,shapes,count)){
                bool found=false;
                for(double angle:{.5235987756,-.5235987756,1.0471975512,-1.0471975512,1.5707963268,-1.5707963268,2.0943951024,-2.0943951024}){
                    Pose candidate=pose;turn(candidate,angle);
                    probe=candidate;advance(probe,look/q.radius_m);
                    if(!clear(pose,probe,q,shapes,count))continue;
                    advance(candidate,step/q.radius_m);
                    if(!clear(pose,candidate,q,shapes,count))continue;
                    next=candidate;found=true;break;
                }
                if(!found&&!direct)break;
            }
        }else if(!direct&&(!q.slide||!slide(pose,next,step,q,shapes,count)))break;
        pose=next;remaining-=step;
    }
    // 单精度引擎向量转回 double 后重新正交化，避免 acos 距离积累误差。
    const auto norm=[](double* v){const double n=std::hypot(v[0],v[1],v[2]);if(n<=0||!std::isfinite(n))return false;
        for(int i=0;i<3;++i)v[i]/=n;return true;};
    double p[]={pose.p.x,pose.p.y,pose.p.z},f[]={pose.f.x,pose.f.y,pose.f.z};
    if(!norm(p))return -1;
    const double radial=p[0]*f[0]+p[1]*f[1]+p[2]*f[2];
    for(int i=0;i<3;++i)f[i]-=radial*p[i];
    if(!norm(f))return -1;
    for(int i=0;i<3;++i){result->p[i]=p[i];result->f[i]=f[i];}
    result->blocked=std::abs(remaining)>1e-9?1:0;
    return 0;
}
inline int32_t vertical_motion(void*,double height,double speed,double gravity,double dt,double out[2]){
    if(!out||!std::isfinite(height)||!std::isfinite(speed)||!std::isfinite(gravity)||!std::isfinite(dt)||
        height<0||gravity<0||dt<0)return -1;
    // 当前球面地表高度仍按玩法的径向高度定义；将实际积分放在适配层。
    out[0]=std::max(0.,height+speed*dt-.5*gravity*dt*dt);
    out[1]=out[0]>0?speed-gravity*dt:0;
    return 0;
}
}
