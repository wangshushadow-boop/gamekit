#include "nautilus/sphere.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
namespace {
Vec3 mix(Vec3 a,double u,Vec3 b,double v) noexcept {return {a.x*u+b.x*v,a.y*u+b.y*v,a.z*u+b.z*v};}
Vec3 cross(Vec3 a,Vec3 b) noexcept {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
Vec3 unit(Vec3 a) noexcept {const auto n=std::hypot(a.x,a.y,a.z);return n>1e-15?scale(a,1/n):Vec3{};}
}
Vec3 scale(Vec3 a,double k) noexcept {return {a.x*k,a.y*k,a.z*k};}
double dot(Vec3 a,Vec3 b) noexcept {return a.x*b.x+a.y*b.y+a.z*b.z;}
double angular(Vec3 a,Vec3 b) noexcept {return std::acos(std::clamp(dot(a,b),-1.,1.));}
Vec3 toward(Vec3 a,Vec3 b) noexcept {
    auto tangent=unit(mix(b,1,a,-dot(a,b)));
    if(dot(tangent,tangent)<.5) tangent=unit(cross(a,std::abs(a.y)>.9?Vec3{1,0,0}:Vec3{0,1,0}));
    return tangent;
}
// 沿最短球面弧平行传输切向量，保持原朝向与运动方向的相对夹角。
Vec3 transport_tangent(Vec3 from,Vec3 to,Vec3 tangent) noexcept {
    const double denominator=1+dot(from,to);
    if(denominator<1e-9)return toward(to,tangent); // 对跖点方向不唯一；固定步不会到达此情况
    const auto sum=mix(from,1,to,1);
    return toward(to,mix(tangent,1,sum,-dot(tangent,to)/denominator));
}
bool valid_unit(Vec3 p) noexcept {
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(std::hypot(p.x,p.y,p.z)-1)<.001;
}
bool valid_pose(Pose p) noexcept {return valid_unit(p.p)&&valid_unit(p.f)&&std::abs(dot(p.p,p.f))<.001;}
void turn(Pose& p,double a) noexcept {p.f=unit(mix(p.f,std::cos(a),cross(p.f,p.p),std::sin(a)));}
void advance(Pose& p,double arc) noexcept {
    const auto old=p;
    p.p=unit(mix(old.p,std::cos(arc),old.f,std::sin(arc)));
    p.f=unit(mix(old.f,std::cos(arc),old.p,-std::sin(arc)));
}
Pose place(double x,double z,double radius) noexcept {
    Pose p;
    if(x!=0||z!=0){p.f=unit({x,0,z});advance(p,std::hypot(x,z)/radius);}
    return p;
}
}
