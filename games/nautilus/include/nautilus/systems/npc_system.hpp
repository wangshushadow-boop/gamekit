#pragma once
#include "gamekit/ai/ai_calculator.hpp"
#include "nautilus/systems/movement_system.hpp"
#include "nautilus/systems/ability_system.hpp"
#include "nautilus/systems/significance_system.hpp"
#include "gamekit/simulation/budget.hpp"
#include "nautilus/weather.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>
namespace YAML {class Node;}
namespace nautilus {
// AI 只查询事实并提交角色意图；动作、物理和重生均由共享角色模拟负责。
struct NpcEffects {
    void* user=nullptr;
    bool (*is_combat_focus)(void*,ActorId) noexcept=nullptr;
    bool (*request_ability)(void*,const AbilityRequest&)=nullptr;
    bool (*can_attack)(void*,ActorId,ActorId)=nullptr;
    // 动作域返回只读能力视图；preview_item 非零时预览真实换装后的绑定。
    AbilityOptions (*ability_options)(void*,const ActorRuntime&,uint64_t)=nullptr;
    AbilityExecution (*execution)(void*,const ActorRuntime&) noexcept=nullptr;
    double (*threat_range)(void*,const ActorRuntime&) noexcept=nullptr;
};
struct NpcStep {
    ActorRegistry& actors;
    gamekit::character::CharacterManager& characters;
    const Config& config;
    const SystemScheduler& scheduler;
    const SignificanceSystem& significance;
    const AbilitySystem& abilities;
    const StatusRules& status_rules;
    SpatialSystem& spatial;
    const MovementSystem& movement;
    Profiler& profiler;
    std::span<const nautilus_bush> bushes;
    const WeatherFrame& environment;
    uint64_t tick,friendship;
    double critical_m;
    NpcEffects effects;
};
// 战术评分参数独立于动作能力配置；不引入新的通用 AI 框架。
struct NpcCombatTactics {
    double alert_range_m=0,disengage_range_m=0,min_chase_duration_s=0,reaction_s=0,engage_fraction=0,projectile_min_range_m=0,melee_reach_bonus=0,projectile_close_penalty=0;
    double approach_penalty_per_m=0,heavy_exposed_bonus=0,stamina_weight=0,switch_margin=0;
    double switch_cooldown_s=0,defense_cooldown_s=0,threat_margin_m=0,max_retreat_s=0;
};
struct AttackChoice {AttackOption option;double score=0;};
class NpcSystem {
public:
    void load_rules(const std::filesystem::path& root);
    void load_combat_tactics(const YAML::Node& document,bool validate_only=false);
    std::optional<AttackChoice> choose_attack(const AbilityOptions& options,double gap,bool exposed)const noexcept;
    const NpcCombatTactics& combat_tactics()const noexcept{return combat_tactics_;}
    void collect_lightweight_intents(NpcStep& step,double dt);
    void collect_weapon_intents(NpcStep& step);
    void prepare(const ActorCommand& command,const NpcEffects& effects);
    void begin_frame() noexcept{far_updates_=far_deferred_=0;}
    nautilus_lod_state lod_state(const SignificanceSystem& significance)const noexcept;
    double forage_radius() const noexcept{return forage_rule_.radius_m;}
    double follow_radius() const noexcept{return follow_rule_.radius_m;}
    gamekit::ai::TargetResult select_food(std::span<const gamekit::ai::Candidate> candidates) const;
    gamekit::ai::TargetResult select_friend(const gamekit::ai::Candidate& candidate) const;
    uint32_t choose_rabbit_action(bool food_available,bool follow_available) const;
private:
    bool due(const NpcStep& step,const ActorRuntime& actor,bool perception)const noexcept;
    bool update_beast_pursuit(NpcStep& step,size_t index,double dt);
    class FarUpdateBudget {
    public:
        explicit FarUpdateBudget(const LodConfig& config);
        bool admit(bool overdue) noexcept;
    private:
        gamekit::simulation::Budget budget_;
        std::optional<std::chrono::steady_clock::time_point> start_;
    };
    void collect_animal_intent(NpcStep& step,size_t index,double dt,FarUpdateBudget& updates);
    uint64_t far_updates_=0,far_deferred_=0;
    std::array<uint32_t,3> lod_counts_{};
    std::vector<double> observer_distances_;
    gamekit::ai::Rule forage_rule_{},follow_rule_{},enemy_rule_{};
    NpcCombatTactics combat_tactics_;
};
}
