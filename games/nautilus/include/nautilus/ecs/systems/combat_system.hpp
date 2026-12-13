#pragma once
#include "nautilus/nautilus_api.h"
#include "nautilus/business/simulation/combat.hpp"
#include "gamekit/character/character_manager.hpp"
#include <optional>
#include <deque>
#include <filesystem>
#include <span>
#include <vector>
#include <utility>
namespace nautilus {
struct ActorRuntime;
struct Config;
class ActionSystem;
using business::simulation::combat::HitFacts;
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
    bool heavy=false,counter=false;
};
// 读取动作和角色快照，提交生命变更、受击反应和命中事件。
class CombatSystem {
public:
    explicit CombatSystem(uint32_t seed):combat_(seed){}
    void load_rules(const std::filesystem::path& root){combat_.load_rules(root);}
    float range(bool projectile)const noexcept{return combat_.range(projectile);}
    bool permits_contact(const ActorRuntime&,const ActionSystem&)const noexcept;
    std::optional<HitSettlement> settle(gamekit::character::CharacterManager&,ActionSystem&,const Config&,
        ActorRuntime& source,ActorRuntime& target,const HitFacts&,const HitReactionFacts&);
    auto& action_commit(ActorId actor,uint64_t serial){return combat_.action_commit(actor,serial);}
    void retire_actor(ActorId actor)noexcept{combat_.retire_actor(actor);}
    bool launch(ActorId actor,uint64_t projectile){return combat_.launch(actor,projectile);}
    void retire_projectile(uint64_t projectile)noexcept{combat_.retire_projectile(projectile);}
    // 在伤害提交处取值，独立于可能被客户端提前读走的表现事件队列。
    struct HitRecord {
        uint64_t player,opponent,event,round;
        float damage;
        bool lethal;
        uint64_t response=0;
    };
    std::vector<HitRecord> take_hits(){return std::exchange(hits_,{});}
    void record_impact(nautilus_impact impact);
    uint32_t read_impacts(std::span<nautilus_impact> out);
private:
    business::simulation::combat::Service combat_;
    uint64_t next_impact_id_=1;
    std::deque<nautilus_impact> impacts_;
    std::vector<HitRecord> hits_;
};
}
