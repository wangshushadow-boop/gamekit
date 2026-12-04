#pragma once
#include "gamekit/ai/ai_calculator.hpp"
#include <filesystem>
#include <span>
namespace nautilus {
// 感知评分和行为选择只依赖输入候选；角色位姿、行为执行与引擎查询由调用方负责。
class NpcSystem {
public:
    void load_rules(const std::filesystem::path& root);
    double forage_radius() const noexcept{return forage_rule_.radius_m;}
    double follow_radius() const noexcept{return follow_rule_.radius_m;}
    gamekit::ai::TargetResult select_food(std::span<const gamekit::ai::Candidate> candidates) const;
    gamekit::ai::TargetResult select_friend(const gamekit::ai::Candidate& candidate) const;
    uint32_t choose_rabbit_action(bool food_available,bool follow_available) const;
private:
    gamekit::ai::Rule forage_rule_{},follow_rule_{};
};
}
