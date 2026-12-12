#pragma once
#include "gamekit/common/vector.h"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace gamekit::math {
using Vec3=gamekit_vec3;
// p 为当前场景的局部位置，f 为方向。是否为单位球面点由具体场景验证。
struct Pose {Vec3 p{0,1,0},f{0,0,-1};};
inline Vec3 scale(Vec3 a,double k)noexcept{return {a.x*k,a.y*k,a.z*k};}
inline Vec3 add(Vec3 a,Vec3 b)noexcept{return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec3 sub(Vec3 a,Vec3 b)noexcept{return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline double dot(Vec3 a,Vec3 b)noexcept{return a.x*b.x+a.y*b.y+a.z*b.z;}
// 球面坐标允许微小长度误差。叉积与点积同比缩放，近点与对跖点都无需 acos 截断。
inline double angular(Vec3 a,Vec3 b)noexcept{
    const Vec3 normal{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    return std::atan2(std::sqrt(dot(normal,normal)),dot(a,b));
}
inline Vec3 surface_meters(Vec3 direction,double radius)noexcept{
    return scale(direction,radius/std::sqrt(dot(direction,direction)));
}
inline bool valid_unit(Vec3 p)noexcept{
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(std::hypot(p.x,p.y,p.z)-1)<.001;
}
inline bool valid_input_direction(Vec3 p)noexcept{return (p.x==0&&p.y==0&&p.z==0)||valid_unit(p);}
}
