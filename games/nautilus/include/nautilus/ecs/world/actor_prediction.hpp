#pragma once
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include <array>
#include <unordered_map>

namespace nautilus {
// 本机估计值与公开目标事实，不包含服务器资产或场景几何的写权限。
struct ActorItemFact {
    uint64_t id=0;
    uint32_t gear=0,slot=0;
};
struct ActorPredictionState {
    explicit ActorPredictionState(ActorId id):actor(id,{ControllerKind::player,1,1}){}
    // 解码和直接构造使用同一组投影约束，验证通过后才可替换本地行。
    bool valid()const;
    ActorRuntime actor;
    ActionActorFacts facts;
    std::array<uint64_t,NAUTILUS_SLOT_COUNT> worn_items{};
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_gears{};
    std::vector<ActorItemFact> items;
};
struct PredictedTargetFact {
    ActorId id=0;
    uint32_t kind=NAUTILUS_APPEARANCE_HUMAN,mode=NAUTILUS_IDLE;
    MotionBodyState body;
    bool attackable=false;
};
// 独立预测内核：场景提供只读查询与本机物理端口，不提供权威效果端口。
class ActorPrediction {
public:
    ActorPrediction(const Config&,const WeaponSystem&,const AbilitySystem&,ActionPolicies,StatusRules,ActorSpatialRules,ActorPredictionState);
    ActorPrediction(const ActorPrediction&)=delete;
    ActorPrediction& operator=(const ActorPrediction&)=delete;
    void restore(ActorPredictionState);
    void sync_targets(std::span<const PredictedTargetFact>);
    ActorRuntime& actor() noexcept{return actors_[0];}
    const ActorRuntime& actor() const noexcept{return actors_[0];}
    const ActionActorFacts& facts() const noexcept{return facts_;}
    ActionSystem& actions() noexcept{return actions_;}
    const ActionSystem& actions() const noexcept{return actions_;}
    void set_world_query(ActorWorldQuery) noexcept;
    void step(const ActorMotionPort&,ActorWorldQuery);
private:
    ActionAccess access();
    ActorWorld actors_;
    ActionActorFacts facts_;
    std::array<uint64_t,NAUTILUS_SLOT_COUNT> worn_items_{};
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_gears_{};
    std::vector<ActorItemFact> items_;
    std::unordered_map<ActorId,bool> targets_;
    ActionSystem actions_;
    ActorSimulation simulation_;
};
}
