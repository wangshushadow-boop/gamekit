#pragma once
#include "nautilus/ecs/components/actor_command.hpp"
#include "nautilus/ecs/components/motion.hpp"
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace nautilus {
// 仅保存输入和移动手势；战斗运行数据属于独立的可选组件。
struct ActorInputState : Steering {
    uint32_t flags_=0;
    int32_t walk_=0,steer_=0;
    std::optional<Vec3> movement_;
    Vec3 facing_{};
    double dodge_distance_m_=0,dodge_invulnerable_s_=0;
    std::vector<double> dodge_curve_;
    // 每条闪避指令保存按键瞬间的方向；nullopt 是原生/网页前滚，零向量表示后撤。
    std::deque<ActorCommand> actions_;
    std::vector<nautilus_action_result> results_; // 最近固定步的准入/提交反馈，不进入快照
};
}
