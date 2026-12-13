#pragma once

#include "gamekit/combat/types.hpp"
#include "nautilus/ecs/components/ability_execution.hpp"
#include <filesystem>
#include <map>
#include <random>
#include <vector>

namespace nautilus::business::simulation::combat {

struct ActorFacts {
    ActorId id;
    uint64_t serial;
    AbilityExecution execution;
    bool alive,controlled,effect_started;
    double elapsed_s,active_end_s;
};

struct HitFacts {
    AbilityKind kind=AbilityKind::melee;
    uint64_t action_serial=0,projectile_id=0;
    bool external_contact=false,blocked=false,perfect=false;
    float distance_m=0,angle_deg=0,attack=0,damage_scale=1,guard_factor=1;
    std::optional<float> range_override;
};

struct TargetFacts {ActorId id;bool alive;float defense;};
// 本步重新判定，许可仅对指定双方生效。
struct Permission {ActorId actor,target;bool allowed;};
struct ActionView {
    AbilityPhase phase;
    ActorId target;
    gamekit::combat::AttackResult attack;
};

// 同一动作的多段扫掠共享记录，拒绝的几何采样也可标记为已处理。
class ActionCommit {
public:
    bool contains(ActorId target)const noexcept;
    void claim_target(ActorId target);
    bool landed=false,once_committed=false,finish_notified=false;
private:
    friend class Service;
    uint64_t serial_=0;
    std::vector<ActorId> targets_;
};

class Service {
public:
    explicit Service(uint32_t seed):rng_(seed){}
    void load_rules(const std::filesystem::path& root);
    float range(bool projectile)const noexcept{return (projectile?projectile_rule_:rule_).range_m;}
    ActionCommit& action_commit(ActorId actor,uint64_t serial);
    void retire_actor(ActorId actor)noexcept;
    bool launch(ActorId actor,uint64_t projectile);
    void retire_projectile(uint64_t projectile)noexcept{flights_.erase(projectile);}
    std::optional<ActionView> resolve_action(const ActorFacts&,const HitFacts&,TargetFacts,Permission);
private:
    float roll();
    std::map<ActorId,ActionCommit> commits_;
    std::map<uint64_t,ActorId> flights_;
    gamekit::combat::Rule rule_{},projectile_rule_{};
    std::mt19937 rng_;
};

} // namespace nautilus::business::simulation::combat
