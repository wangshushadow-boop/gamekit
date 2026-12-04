#pragma once
#include "gamekit/ai/ai_calculator.hpp"
#include "nautilus/systems/movement_system.hpp"
#include "nautilus/systems/ability_system.hpp"
#include "nautilus/systems/significance_system.hpp"
#include "nautilus/core/budget_manager.hpp"
#include "nautilus/weather.hpp"
#include <array>
#include <filesystem>
#include <span>
namespace nautilus {
// NPC 执行只能提交命中、重生和消息；不会访问 Game 或库存、玩家输入。
struct NpcEffects {
    void* user=nullptr;
    bool (*advance_innate)(void*,ActorRuntime&,double)=nullptr;
    void (*respawn)(void*,size_t)=nullptr;
    void (*say)(void*,uint32_t)=nullptr;
    bool (*is_combat_focus)(void*,ActorId) noexcept=nullptr;
    bool (*request_attack)(void*,const ActorCommand&)=nullptr;
    bool (*update_weapon)(void*,ActorRuntime&,double)=nullptr;
    bool (*can_attack)(void*,ActorId,ActorId)=nullptr;
    double (*weapon_range)(void*,const ActorRuntime&) noexcept=nullptr;
    uint32_t (*guard_flag)(void*,const ActorRuntime&) noexcept=nullptr; // 由能力绑定返回真实防御通道
    double (*charge_time)(void*,const ActorRuntime&) noexcept=nullptr;
    double (*item_range)(void*,const ActorRuntime&,uint64_t) noexcept=nullptr;
    InputChannel (*attack_channel)(void*,const ActorRuntime&) noexcept=nullptr;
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
    MovementSystem& movement;
    Profiler& profiler;
    std::span<const nautilus_bush> bushes;
    const WeatherFrame& environment;
    uint64_t tick,friendship;
    double critical_m;
    NpcEffects effects;
};
class NpcSystem {
public:
    void load_rules(const std::filesystem::path& root);
    double weapon_charge_time(const ActorRuntime& actor,const ActionSystem& actions,const Config& config)const noexcept;
    void update(NpcStep& step,double dt);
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
    void update_animal(NpcStep& step,size_t index,double dt);
    BudgetManager budget_;
    uint64_t far_updates_=0,far_deferred_=0;
    std::array<uint32_t,3> lod_counts_{};
    gamekit::ai::Rule forage_rule_{},follow_rule_{};
};
}
