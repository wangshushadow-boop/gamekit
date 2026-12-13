#pragma once
#include "nautilus/nautilus_api.h"
#include "gamekit/combat/types.hpp"
#include "gamekit/character/character_manager.hpp"
#include <map>
#include <optional>
#include <vector>
#include <deque>
#include <filesystem>
#include <random>
#include <span>
namespace nautilus {
struct ActorRuntime;
struct Config;
class ActionSystem;
// 独立的权威结算输入：空间适配器确认可见性、接触、格挡几何和量纲。
// 原始体力、生命与属性由角色模块持有，不由碰撞检测器修改。
struct HitFacts {
    uint64_t action_serial=0; // 近战和冲撞绑定全身动作，已发射的投射物独立飞行。
    bool projectile=false,external_contact=false,blocked=false,perfect=false;
    float distance_m=0,angle_deg=0,attack=0,damage_scale=1,guard_factor=1;
    std::optional<float> range_override;
};
struct HitSettlement {
    gamekit::combat::AttackResult attack{};
    gamekit::character::ResourceChange health{};
    float damage=0;
    uint32_t impact_flags=0;
};
// 空间适配器仅提供冲量方向、接触与攻击语义；受击规则不读取场景坐标。
struct HitReactionFacts {
    nautilus_vec3 push_direction{};
    double impact_scale=1.;
    bool innate=false,launched=false,heavy=false,counter=false;
};
// 每个角色实例的当前动作序号只有一个账本。它只存在于权威结算域，
// 不进入共享模拟或预测快照，也不存放任何地表扫掠几何。
struct AuthorityActionCommit {
    uint64_t serial=0;
    std::vector<uint64_t> targets;
    bool landed=false,once_committed=false,finish_notified=false;
    bool contains(uint64_t id)const noexcept;
    bool claim_target(uint64_t id);
};
// 权威战斗规则、随机数、提交账本与命中事件独立所有。
class CombatSystem {
public:
    explicit CombatSystem(uint32_t seed):rng_(seed){}
    void load_rules(const std::filesystem::path& root);
    float range(bool projectile)const noexcept{return (projectile?projectile_rule_:rule_).range_m;}
    bool permits_contact(const ActorRuntime&,const ActionSystem&)const noexcept;
    std::optional<HitSettlement> settle(gamekit::character::CharacterManager&,ActionSystem&,const Config&,
        ActorRuntime& source,ActorRuntime& target,const HitFacts&,const HitReactionFacts&);
    AuthorityActionCommit& action_commit(uint64_t actor,uint64_t serial);
    void retire_actor(uint64_t actor)noexcept{commits_.erase(actor);}
    void record_impact(nautilus_impact impact);
    uint32_t read_impacts(std::span<nautilus_impact> out);
private:
    float roll();
    std::map<uint64_t,AuthorityActionCommit> commits_;
    gamekit::combat::Rule rule_{},projectile_rule_{};
    std::mt19937 rng_;
    uint64_t next_impact_id_=1;
    std::deque<nautilus_impact> impacts_;
};
}
