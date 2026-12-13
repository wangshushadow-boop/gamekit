#pragma once
#include "nautilus/rules/spatial_rules.hpp"
#include "nautilus/ecs/components/motion.hpp"
#include <cstdint>
#include <optional>

namespace nautilus {
// 受阻时可能已产生有效位移，只有拒绝才保留原状。
enum class MotionResult {rejected,blocked,moved};

// 只读目标运动事实。世界查询不持有或推进动作时钟；未知目标与已失效目标分开处理。
struct MotionTarget {
    uint64_t id=0;
    Vec3 position{};
    SpatialFrame frame;
    bool attackable=false,visible=false;
    uint32_t kind=0;
};
// 回调只在当前步内同步使用。提交者把碰撞后的真实位姿写回同一份状态。
struct MotionPort {
    void* user=nullptr;
    double (*adjust_speed)(void*,Pose,double)=nullptr;
    MotionResult (*submit)(void*,MotionBodyState&,const MotionStep&,double)=nullptr;
    SpatialFrame (*frame)(void*)=nullptr;
    std::optional<MotionTarget> (*target)(void*,uint64_t)=nullptr;
    bool partial_world=false,restore_idle_facing=false;
};
}
