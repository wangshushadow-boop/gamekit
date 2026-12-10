#pragma once
#include "nautilus/systems/action/ability_actions.hpp"

namespace nautilus {
// 换装申请、时间线中点提交；装备实例归属仍由 InventorySystem 持有。
class EquipmentActions {
public:
    EquipmentActions(ActionContext& ctx,const ActionQueries& queries,AbilityActions& abilities):ctx_(ctx),queries_(queries),abilities_(abilities){}
    std::optional<uint32_t> switch_slot(const ActorRuntime& actor,uint64_t item)const;
    bool request_switch(ActorRuntime& actor,uint64_t item);
    void update_switch(ActorRuntime& actor,double dt);
    CommandGate switch_gate(const ActorRuntime& actor) const;
    void start_switch(ActorRuntime& actor);
private:
    ActionContext& ctx_;
    const ActionQueries& queries_;
    AbilityActions& abilities_;
};
}
