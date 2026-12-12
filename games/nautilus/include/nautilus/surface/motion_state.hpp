#pragma once
#include "nautilus/ecs/systems/motion_ports.hpp"
namespace nautilus {
// 地表物理参考系以局部径向为 Y 轴。通用层不读取这三个分量的地表含义。
inline double& surface_height(MotionBodyState& s) noexcept{return s.frame_offset_m.y;}
inline double surface_height(const MotionBodyState& s) noexcept{return s.frame_offset_m.y;}
inline double& surface_vertical_speed(MotionBodyState& s) noexcept{return s.frame_velocity_mps.y;}
inline double surface_vertical_speed(const MotionBodyState& s) noexcept{return s.frame_velocity_mps.y;}
inline double& surface_support_offset(MotionBodyState& s) noexcept{return s.support.anchor_m.y;}
inline double surface_support_offset(const MotionBodyState& s) noexcept{return s.support.anchor_m.y;}
inline void sync_surface_motion(MotionBodyState& s)noexcept{
    s.support.contact=surface_height(s)>0||surface_vertical_speed(s)!=0?MotionContact::detached:MotionContact::supported;
    s.support.launch_axis={0,1,0};
}
inline void apply_surface_launch(MotionBodyState& s,const std::optional<Vec3>& velocity)noexcept{
    if(velocity){s.frame_velocity_mps=*velocity;sync_surface_motion(s);}
}
inline void reset_surface_motion(MotionBodyState& s)noexcept{
    s.frame_offset_m={};s.frame_velocity_mps={};s.support={};s.requested_launch_velocity.reset();sync_surface_motion(s);
}
}
