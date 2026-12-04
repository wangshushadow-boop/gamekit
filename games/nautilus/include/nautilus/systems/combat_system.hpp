#pragma once
#include "nautilus/nautilus_api.h"
#include "gamekit/combat/combat_calculator.hpp"
#include <deque>
#include <filesystem>
#include <random>
#include <span>
namespace nautilus {
// 权威战斗规则、随机数与命中事件独立所有；角色状态由业务协调者提交。
class CombatSystem {
public:
    explicit CombatSystem(uint32_t seed):rng_(seed){}
    void load_rules(const std::filesystem::path& root);
    const gamekit::combat::Rule& normal_rule() const noexcept{return rule_;}
    const gamekit::combat::Rule& projectile_rule() const noexcept{return projectile_rule_;}
    float roll();
    void record_impact(nautilus_impact impact);
    uint32_t read_impacts(std::span<nautilus_impact> out);
private:
    gamekit::combat::Rule rule_{},projectile_rule_{};
    std::mt19937 rng_;
    uint64_t next_impact_id_=1;
    std::deque<nautilus_impact> impacts_;
};
}
