#pragma once
#include "nautilus/actor/spatial_math.hpp"
namespace nautilus {
Vec3 toward(Vec3 a,Vec3 b) noexcept;
// 水平总视角；在观察者脚下的球面切平面上比较朝向。
inline constexpr double enemy_view_angle_deg=120.;
inline bool in_enemy_view(Pose observer,Vec3 target) noexcept{
    return dot(observer.p,target)>1.-1e-15||
        dot(observer.f,toward(observer.p,target))>=std::cos(enemy_view_angle_deg*std::numbers::pi/360.)-1e-10;
}
Vec3 transport_tangent(Vec3 from,Vec3 to,Vec3 tangent) noexcept;
bool valid_pose(Pose p) noexcept;
void turn(Pose& p,double angle) noexcept;
void advance(Pose& p,double arc) noexcept;
Pose place(double x,double z,double radius) noexcept;
}
