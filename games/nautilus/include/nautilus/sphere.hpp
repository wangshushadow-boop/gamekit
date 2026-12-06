#pragma once
#include <cmath>
#include <numbers>
#include "nautilus_api.h"
namespace nautilus {
using Vec3=nautilus_vec3;
struct Pose { Vec3 p{0,1,0},f{0,0,-1}; };
double dot(Vec3 a,Vec3 b) noexcept;
double angular(Vec3 a,Vec3 b) noexcept;
Vec3 toward(Vec3 a,Vec3 b) noexcept;
// 水平总视角；在观察者脚下的球面切平面上比较朝向。
inline constexpr double enemy_view_angle_deg=120.;
inline bool in_enemy_view(Pose observer,Vec3 target) noexcept{
    return dot(observer.p,target)>1.-1e-15||
        dot(observer.f,toward(observer.p,target))>=std::cos(enemy_view_angle_deg*std::numbers::pi/360.)-1e-10;
}
Vec3 transport_tangent(Vec3 from,Vec3 to,Vec3 tangent) noexcept;
Vec3 scale(Vec3 a,double k) noexcept;
bool valid_pose(Pose p) noexcept;
bool valid_unit(Vec3 p) noexcept;
inline bool valid_input_direction(Vec3 p) noexcept {return (p.x==0&&p.y==0&&p.z==0)||valid_unit(p);}
void turn(Pose& p,double angle) noexcept;
void advance(Pose& p,double arc) noexcept;
Pose place(double x,double z,double radius) noexcept;
}
