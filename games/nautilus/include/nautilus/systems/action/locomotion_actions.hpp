#pragma once
#include "nautilus/systems/action/ability_actions.hpp"

namespace nautilus {
// 移动动作准入及初始条件；真实位移和碰撞仍由 MovementSystem 执行。
class LocomotionActions {
public:
    LocomotionActions(ActionContext& ctx,const ActionQueries& queries,AbilityActions& abilities):ctx_(ctx),queries_(queries),abilities_(abilities){}
    CommandGate jump_gate(const ActorRuntime& actor) const;
    CommandGate air_jump_gate(bool ready) const;
    CommandGate jump_charge_gate(const ActorRuntime& actor) const;
    CommandGate dodge_gate(const ActorRuntime& actor,uint32_t kind) const;
    void press_jump(ActorRuntime& actor);
    void jump(ActorRuntime& actor);
    bool dodge(ActorRuntime& actor, uint32_t kind,std::optional<Vec3> direction);
    void tick_jump_charge(ActorRuntime& actor,double dt);
private:
    ActionContext& ctx_;
    const ActionQueries& queries_;
    AbilityActions& abilities_;
};
}
