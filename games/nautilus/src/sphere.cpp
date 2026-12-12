#include "nautilus/sphere.hpp"
#include "gamekit/movement/motion.hpp"
#include <cmath>
namespace nautilus {
namespace {
Vec3 mix(Vec3 a,double u,Vec3 b,double v) noexcept {return {a.x*u+b.x*v,a.y*u+b.y*v,a.z*u+b.z*v};}
Vec3 cross(Vec3 a,Vec3 b) noexcept {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
Vec3 unit(Vec3 a) noexcept {const auto n=std::hypot(a.x,a.y,a.z);return n>1e-15?scale(a,1/n):Vec3{};}
}
Vec3 toward(Vec3 a,Vec3 b) noexcept {
    auto tangent=unit(gamekit::movement::project_on_plane(b,a));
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
bool valid_pose(Pose p) noexcept {return valid_unit(p.p)&&valid_unit(p.f)&&std::abs(dot(p.p,p.f))<.001;}
void turn(Pose& p,double a) noexcept {
    // 地表转向约定为绕外法线顺时针转动。
    p.f=unit(gamekit::movement::rotate_about_axis(p.f,p.p,-a));
}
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
