#pragma once
#include "nautilus/nautilus_api.h"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace nautilus {
using Vec3=nautilus_vec3;
// p 为当前场景的局部位置，f 为方向。是否为单位球面点由具体场景验证。
struct Pose {Vec3 p{0,1,0},f{0,0,-1};};
inline Vec3 scale(Vec3 a,double k)noexcept{return {a.x*k,a.y*k,a.z*k};}
inline Vec3 add(Vec3 a,Vec3 b)noexcept{return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec3 sub(Vec3 a,Vec3 b)noexcept{return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline double dot(Vec3 a,Vec3 b)noexcept{return a.x*b.x+a.y*b.y+a.z*b.z;}
inline double angular(Vec3 a,Vec3 b)noexcept{return std::acos(std::clamp(dot(a,b),-1.,1.));}
inline bool valid_unit(Vec3 p)noexcept{
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(std::hypot(p.x,p.y,p.z)-1)<.001;
}
inline bool valid_input_direction(Vec3 p)noexcept{return (p.x==0&&p.y==0&&p.z==0)||valid_unit(p);}
}
