#pragma once
#include "gamekit/movement/space.hpp"
#include <cstdint>
#include <optional>
#include <span>

namespace gamekit::movement {
using math::dot;
using math::scale;
using math::add;

// 无碰撞时按恒定加速度求位移；碰撞求解器使用末速度进行扫掠。
struct VerticalStep {double height,speed;};
inline VerticalStep vertical_step(double height,double speed,double gravity,double dt) noexcept {
    return {height+speed*dt-.5*gravity*dt*dt,speed-gravity*dt};
}
inline Vec3 translate(Vec3 position,Vec3 velocity,double dt) noexcept {
    return add(position,scale(velocity,dt));
}
enum class MotionContact : uint8_t { unconstrained, supported, detached };
// 场景决定局部物理参考系。无接触场景不提供支撑或起跳轴。
struct MotionSupport {
    MotionContact contact=MotionContact::unconstrained;
    Vec3 anchor_m{},launch_axis{};
};
struct MotionBodyState {
    Pose pose;
    // 位移、速度均为场景局部物理参考系中的三维量，不解释为地表高度。
    Vec3 frame_offset_m{},frame_velocity_mps{};
    MotionSupport support;
    std::optional<Vec3> requested_launch_velocity;
    bool detached()const noexcept{return support.contact==MotionContact::detached||requested_launch_velocity.has_value();}
    bool supported()const noexcept{return support.contact==MotionContact::supported&&!requested_launch_velocity;}
    bool can_launch()const noexcept{return dot(support.launch_axis,support.launch_axis)>1e-12;}
    void request_launch(double speed)noexcept{
        if(can_launch())requested_launch_velocity=scale(support.launch_axis,speed);
    }
};
enum class Curve {none,smooth,sampled};
inline double curve_progress(Curve command,double elapsed,double duration,std::span<const double> curve) noexcept {
    if(!(duration>0)||!std::isfinite(elapsed)||command==Curve::none)return 0;
    const double t=std::clamp(elapsed/duration,0.,1.);
    if(command==Curve::smooth)return t*t*(3-2*t);
    if(curve.empty())return 0;
    const double x=t*(curve.size()-1);
    const auto i=static_cast<std::size_t>(x);
    return i+1==curve.size()?curve.back():std::lerp(curve[i],curve[i+1],x-i);
}

// 来源仅作标记，模块不决定优先级。
enum class MotionSource : uint8_t { none, locomotion, approach, action, forced };
struct MotionContribution {
    MotionSource source=MotionSource::none;
    Vec3 direction{};
    double distance_m=0,seconds=0,limit_m=0;
    bool slide=false,avoid=false;
    bool active()const noexcept{return source!=MotionSource::none&&std::abs(distance_m)>1e-12&&seconds>0;}
};
// 物理输入为米制位移；场景后端负责实际运动与碰撞。
struct MotionStep {Vec3 delta{};bool slide=false,avoid=false,keep_facing=true;std::optional<Vec3> launch_velocity;};
struct MotionFeedback {MotionSource source=MotionSource::none;bool moved=false;};
inline Vec3 action_direction(Vec3 origin,std::optional<Vec3> target)noexcept{
    if(!target)return {};
    const Vec3 d{target->x-origin.x,target->y-origin.y,target->z-origin.z};
    const double length=std::sqrt(dot(d,d));
    return length>1e-8?scale(d,1/length):Vec3{};
}
struct Impulse {
    double push_remaining_m=0,push_remaining_s=0;
    Vec3 push_direction{};
};
// 按本步时长消耗外部给定的位移预算，不持有跨步状态。
MotionContribution consume_impulse(Impulse&,Pose,double dt,const ActorSpatialRules&) noexcept;
using SpeedAdjustment=double (*)(void*,Pose,double);
Vec3 displacement(const MotionContribution&,Pose,SpeedAdjustment adjust=nullptr,void* user=nullptr);
}
