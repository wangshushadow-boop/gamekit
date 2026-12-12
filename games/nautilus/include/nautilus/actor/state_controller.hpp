#pragma once
#include "nautilus/actor/actor_command.hpp"
#include "nautilus/actor/state_tags.hpp"
#include <filesystem>
namespace nautilus {
// 移动域不占用时间线；全身动作和装备组拥有独立时钟，但默认互斥。
enum class ActionGroup : uint8_t { none,body,equipment };
struct ActionRule : gamekit::action::Policy {
    gamekit::action::Tags granted_tags=0;
    ActionGroup group=ActionGroup::body;
};
struct ActionPolicies {
    ActionRule attack,evade,jump,charge,weapon_switch,guard,sprint,air_jump;
};
ActionPolicies load_action_policies(const std::filesystem::path& path);
struct GroupRules {
    bool body_equipment_exclusive=true;
};
GroupRules load_group_rules(const std::filesystem::path& path);
struct StatusRules {
    bool guard_stun_interrupts=true;
    bool hit_stun_pauses=true;
};
StatusRules load_status_rules(const std::filesystem::path& path);
using gamekit::action::Admission;
using gamekit::action::CommandGate;
// 状态视图是按需派生的只读快照，不是第二份权威状态。
struct StateView {
    gamekit::action::Tags lifecycle=0,locomotion=0,action=0,equipment=0,effect=0,input=0;
    gamekit::action::Tags tags() const noexcept{return lifecycle|locomotion|action|equipment|effect|input;}
};
struct StateContext {
    bool armed=false,guard_capable=false,projectile_capable=false;
    bool dodge_invulnerable=false,movement_restricted=false,guard_input=false;
};
struct ActorRuntime;
class StateController {
public:
    using Groups=gamekit::action::Groups<ActorCommand,2>;
    using Controller=Groups::Channel;
    using SlotSnapshot=Groups::SlotSnapshot;
    struct Snapshot {SlotSnapshot body,equipment;};
    StateController(){configure({});}
    Snapshot snapshot()const{
        const auto data=groups_.snapshot();
        return {data[0],data[1]};
    }
    bool restore(const Snapshot& data){return groups_.restore({data.body,data.equipment});}
    Controller& body()noexcept{return groups_.channel(0);}
    const Controller& body()const noexcept{return groups_.channel(0);}
    Controller& equipment()noexcept{return groups_.channel(1);}
    const Controller& equipment()const noexcept{return groups_.channel(1);}
    bool configure(GroupRules rules)noexcept{return groups_.exclude(0,1,rules.body_equipment_exclusive);}
    CommandGate start_gate(uint32_t action,double duration,const ActionRule& rule) const noexcept;
    bool can_start(uint32_t action,double duration,const ActionRule& rule,gamekit::action::Tags tags) const noexcept;
    bool start(const ActorCommand& command,double duration,const ActionRule& rule,gamekit::action::Tags tags) noexcept;
    // 取消窗口是业务输入，优先级仅用于缓冲竞争，不绕过取消条件。
    CommandGate arbitration_gate(const ActionRule& rule,bool conflict,bool cancel_allowed,bool may_buffer,
        gamekit::action::Tags occupied=0,uint32_t cancel_action=0) const noexcept;
    Admission arbitrate(const ActionRule& rule,gamekit::action::Tags tags,bool conflict,bool cancel_allowed,bool may_buffer) const noexcept{
        if(!(tags&action_tags::alive))return Admission::reject;
        return arbitration_gate(rule,conflict,cancel_allowed,may_buffer).decide(tags);
    }
    gamekit::action::Tags granted_tags() const noexcept{return groups_.granted_tags();}
    void reset() noexcept{groups_.reset();}
    StateView view(const ActorRuntime& actor,const StateContext& context={}) const noexcept;
private:
    Groups groups_;
    static constexpr size_t index(ActionGroup group)noexcept{
        return group==ActionGroup::body?0:group==ActionGroup::equipment?1:2;
    }
};
}
