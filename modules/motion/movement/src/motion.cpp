#include "gamekit/movement/motion.hpp"
#include <algorithm>
#include <cmath>

namespace gamekit::movement {
namespace {
bool valid_step(double dt) noexcept {return dt>0&&std::isfinite(dt);}
}

AxisStep integrate(double velocity,double acceleration,double dt) noexcept {
    if(!valid_step(dt)||!std::isfinite(acceleration))return {0,velocity};
    const double change=acceleration*dt;
    return {(velocity+.5*change)*dt,velocity+change};
}

LinearStep integrate(Vec3 velocity,Vec3 acceleration,double dt) noexcept {
    if(!valid_step(dt)||!std::isfinite(acceleration.x)||!std::isfinite(acceleration.y)||
       !std::isfinite(acceleration.z))return {{},velocity};
    const auto change=math::scale(acceleration,dt);
    const auto mean=math::add(velocity,math::scale(change,.5));
    return {math::scale(mean,dt),math::add(velocity,change)};
}

Vec3 displacement(Vec3 direction,double speed,double dt,double limit_m) noexcept {
    if(!valid_step(dt)||!std::isfinite(speed)||!(limit_m>=0))return {};
    return math::scale(direction,std::clamp(speed*dt,-limit_m,limit_m));
}

DistanceStep step_distance(double remaining_m,double remaining_s,double dt) noexcept {
    if(!valid_step(dt)||!valid_step(remaining_s)||!std::isfinite(remaining_m))return {};
    if(dt>=remaining_s)return {remaining_m,remaining_s};
    return {remaining_m*(dt/remaining_s),dt};
}

Vec3 project_on_plane(Vec3 value,Vec3 normal) noexcept {
    return math::sub(value,math::scale(normal,math::dot(value,normal)));
}

Vec3 rotate_about_axis(Vec3 value,Vec3 axis,double radians) noexcept {
    const Vec3 cross{axis.y*value.z-axis.z*value.y,
                     axis.z*value.x-axis.x*value.z,
                     axis.x*value.y-axis.y*value.x};
    const double c=std::cos(radians);
    const auto parallel=math::scale(axis,math::dot(axis,value)*(1.-c));
    return math::add(math::add(math::scale(value,c),math::scale(cross,std::sin(radians))),parallel);
}
}
