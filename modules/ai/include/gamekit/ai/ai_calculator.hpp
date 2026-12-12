#pragma once
#include "ai_types.hpp"
#include <span>
namespace gamekit::ai {
bool valid_rule(const Rule&) noexcept;
Error calculate_perception(const Rule&,std::span<const Candidate>,std::span<std::uint32_t>) noexcept;
Error select_target(const Rule&,std::span<const Candidate>,TargetResult&) noexcept;
struct UtilityTerm {double value,weight;};
// 游戏提供观测量及有符号权重。错误时保持原输出。
Error score_behavior(std::span<const UtilityTerm> terms,double& out) noexcept;
Error choose_action(std::span<const ActionOption>,std::uint32_t&) noexcept;
Error calculate_steering(const SteeringInput&,Vec3&) noexcept;
Error calculate_formation(const FormationInput&,std::span<Vec3>) noexcept;
bool valid_behavior(const Behavior&) noexcept;
Error decide(const Rule&,const DecisionInput&,std::span<const Candidate>,std::span<const Behavior>,Intent&) noexcept;
Error decide_batch(const Rule&,std::span<const DecisionInput>,std::span<const Candidate>,std::span<const Behavior>,std::span<Intent>) noexcept;
}
