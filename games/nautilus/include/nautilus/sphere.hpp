#pragma once
#include "nautilus_api.h"
namespace nautilus {
using Vec3=nautilus_vec3;
struct Pose { Vec3 p{0,1,0},f{0,0,-1}; };
double dot(Vec3 a,Vec3 b) noexcept;
double angular(Vec3 a,Vec3 b) noexcept;
Vec3 toward(Vec3 a,Vec3 b) noexcept;
Vec3 transport_tangent(Vec3 from,Vec3 to,Vec3 tangent) noexcept;
Vec3 scale(Vec3 a,double k) noexcept;
bool valid_pose(Pose p) noexcept;
bool valid_unit(Vec3 p) noexcept;
void turn(Pose& p,double angle) noexcept;
void advance(Pose& p,double arc) noexcept;
Pose place(double x,double z,double radius) noexcept;
}
