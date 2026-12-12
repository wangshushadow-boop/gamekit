#pragma once
#include "nautilus/actor/spatial_rules.hpp"
#include "nautilus/sphere.hpp"
#include "nautilus/surface/motion_state.hpp"
#include "nautilus/systems/combat_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <span>
namespace nautilus {
// 地表位置为单位球面法线，物理点以米为单位。共享模拟不读取此约定。
inline double surface_foot_radius(const MotionBodyState& a,double radius,double terrain_height)noexcept{
    return radius+terrain_height+surface_height(a)+surface_support_offset(a);
}
inline SpatialFrame surface_frame(Vec3 up,double radius)noexcept{return {surface_meters(up,radius),up};}
inline SpatialFrame surface_actor_frame(const MotionBodyState& a,double radius,double height)noexcept{
    return surface_frame(a.pose.p,surface_foot_radius(a,radius,height));
}
inline SpatialRelation surface_relation(Pose a,SpatialFrame frame,Vec3 b,SpatialFrame target,double radius)noexcept{
    const auto path=angular(a.p,b)*radius;
    const auto elevation=std::sqrt(dot(target.origin,target.origin))-std::sqrt(dot(frame.origin,frame.origin));
    return {path,std::hypot(path,elevation),elevation,path<.001?a.f:toward(a.p,b)};
}
// radius 引用来自场景长期存活的配置，不持有引擎或场景状态。
inline ActorSpatialRules surface_spatial_rules(const double& radius)noexcept{
    static constexpr ActorSpatialRules::Operations ops{
        [](const void* u,Vec3 a,Vec3 b)noexcept{return angular(a,b)*(*static_cast<const double*>(u));},
        [](const void*,Vec3 a,Vec3 b)noexcept{return toward(a,b);},
        [](const void*,Pose a,Vec3 d)noexcept{return toward(a.p,d);},
        [](const void*,Pose& a,double radians)noexcept{turn(a,radians);},
        [](const void*,Vec3 a,Vec3 b,Vec3 d)noexcept{return transport_tangent(a,b,d);},
        [](const void* u,Vec3 a,Vec3 b,Vec3 d)noexcept{return dot(sub(b,a),d)*(*static_cast<const double*>(u));},
        [](const void* u,Pose a,SpatialFrame frame,Vec3 b,SpatialFrame target)noexcept{
            return surface_relation(a,frame,b,target,*static_cast<const double*>(u));
        },
        [](const void*,const SpatialRelation& r,double stop)noexcept{
            return r.path_m-std::sqrt(std::max(0.,stop*stop-r.transverse_m*r.transverse_m));
        },
        [](const void*,Pose& pose,Vec3 direction,double max_radians)noexcept{
            const auto desired=toward(pose.p,direction);
            Pose right=pose;turn(right,std::numbers::pi/2);
            turn(pose,std::clamp(std::atan2(dot(right.f,desired),dot(pose.f,desired)),-max_radians,max_radians));
        },
        [](const void*,Pose pose,Vec3 from,Vec3 to,double t)noexcept{
            Pose aim{pose.p,toward(pose.p,from)};
            const auto dest=toward(aim.p,to);
            Pose right=aim;turn(right,std::numbers::pi/2);
            turn(aim,t*std::atan2(dot(right.f,dest),dot(aim.f,dest)));
            return aim.f;
        }
    };
    return {&radius,ops};
}
// 当前地表的分类及速度倍率由运动规则唯一维护，AI 查询、快照和预测均复用。
inline bool motion_is_water_surface(uint32_t surface) noexcept {
    return surface==NAUTILUS_WATER||surface==NAUTILUS_RIVER;
}
inline double motion_surface_scale(uint32_t surface) noexcept {
    return motion_is_water_surface(surface)?.5:1.;
}
// 沿同一地表采样计算坡面步速。服务端与预测均先计算米制位移再进入 Jolt。
template<class TerrainHeight>
double motion_ground_speed(Pose direction,double speed_mps,double radius,double gravity,TerrainHeight&& height) noexcept {
    if(speed_mps==0)return 0;
    constexpr double stride_m=.4,response_s=.3;
    const double half_arc=std::copysign(.5*stride_m/radius,speed_mps);
    Pose behind=direction;
    advance(behind,-half_arc);advance(direction,half_arc);
    const double rise=height(direction.p)-height(behind.p),path=std::hypot(stride_m,rise);
    const double speed=std::abs(speed_mps);
    const double along=std::clamp(speed-gravity*rise/path*response_s,.5*speed,1.3*speed);
    return std::copysign(along*(stride_m/path),speed_mps);
}
// 同一球面遮挡计算供权威参考查询与客户端已知场景复用。
inline bool surface_segment_blocked(Vec3 a,Vec3 b,std::span<const double> spheres,
    double radius,double margin,bool escape)noexcept{
    const Vec3 d{b.x-a.x,b.y-a.y,b.z-a.z};
    const double len2=dot(d,d);
    constexpr double epsilon=1e-10;
    for(size_t n=0;n+3<spheres.size();n+=4){
        const auto* s=spheres.data()+n;
        const Vec3 v{a.x-s[0],a.y-s[1],a.z-s[2]},end{b.x-s[0],b.y-s[1],b.z-s[2]};
        const double r=radius>0?2*radius*std::sin((s[3]+margin)/(2*radius)):s[3]+margin;
        const auto start2=dot(v,v),end2=dot(end,end);
        const auto t=len2>0?std::clamp(-dot(v,d)/len2,0.,1.):0.;
        const Vec3 closest{v.x+d.x*t,v.y+d.y*t,v.z+d.z*t};
        const auto near2=dot(closest,closest);
        if(escape&&start2<r*r&&end2>start2+epsilon&&near2>=start2-epsilon)continue;
        if(near2<r*r-epsilon)return true;
    }
    return false;
}
template<class TerrainHeight>
std::optional<double> ray_terrain_distance(Vec3 origin,Vec3 direction,double length,double radius,TerrainHeight&& height){
    const auto below=[&](double t){
        const auto p=add(origin,scale(direction,t));const auto radial=std::sqrt(dot(p,p));
        return radial<1e-9||radial<=radius+height(scale(p,1/radial));
    };
    const double end=std::min(length,std::max(0.,-dot(origin,direction))+2*radius);
    for(double t=0;;t=std::min(t+.25,end)){
        if(below(t)){
            double lo=std::max(0.,t-.25),hi=t;
            for(int i=0;i<8;++i){const double mid=(lo+hi)*.5;if(below(mid))hi=mid;else lo=mid;}
            return hi;
        }
        if(t>=end)break;
    }
    return {};
}
}
