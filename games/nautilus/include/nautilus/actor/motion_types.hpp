#pragma once
#include "nautilus/geometry.hpp"
#include <cmath>
#include <cstdint>
#include <optional>

namespace nautilus {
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

// 运动来源只作标记，优先级由运动策略决定。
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

// 击退的剩余距离、时间和方向随角色保存。
struct PushMotion {
    double push_remaining_m=0,push_remaining_s=0;
    Vec3 push_direction{};
};
}
