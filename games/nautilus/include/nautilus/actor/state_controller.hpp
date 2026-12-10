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
enum class Admission : uint8_t { reject, start, interrupt, buffer };
// 装备、目标与时钟等事实由权威角色提取；同一值对象也可在客户端的预测标签上求值。
struct CommandGate {
    gamekit::action::Policy policy{};
    Admission permitted=Admission::reject,blocked=Admission::reject;
    gamekit::action::Tags reject_tags=0;
    gamekit::action::Tags occupied_tags=0;
    uint32_t cancel_action=0;
    double stamina=0.,cost=0.;
    static bool enough_stamina(double available,double amount) noexcept{return available+1e-6>=amount;}
    static Admission conflict_result(bool cancel,Admission fallback) noexcept{return cancel?Admission::interrupt:fallback;}
    Admission decide(gamekit::action::Tags tags,gamekit::action::Tags pending=0,uint32_t cancellations=0,double spent=0.) const noexcept{
        if((tags|pending)&reject_tags)return Admission::reject;
        if(!policy.permits(tags|pending))return blocked;
        auto result=permitted;
        if(result==Admission::start||result==Admission::interrupt){
            if(pending&occupied_tags)result=conflict_result((cancellations&cancel_action)!=0,blocked);
            if((result==Admission::start||result==Admission::interrupt)&&cost>0.&&!enough_stamina(stamina-spent,cost))return Admission::reject;
        }
        return result;
    }
};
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
    using Controller=gamekit::action::Controller<ActorCommand>;
    struct SlotSnapshot {
        gamekit::action::Timeline::Snapshot timeline;
        gamekit::action::Tags grants=0;
        std::optional<gamekit::action::PriorityBuffer<ActorCommand>::Entry> buffered;
    };
    struct Snapshot {SlotSnapshot body,equipment;};
    Snapshot snapshot()const;
    bool restore(const Snapshot& snapshot);
    Controller& body() noexcept{return body_.controller;}
    const Controller& body() const noexcept{return body_.controller;}
    Controller& equipment() noexcept{return equipment_.controller;}
    const Controller& equipment() const noexcept{return equipment_.controller;}
    void configure(GroupRules rules) noexcept{rules_=rules;}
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
    gamekit::action::Tags granted_tags() const noexcept;
    void reset() noexcept{body_.controller.reset();equipment_.controller.reset();body_.grants=equipment_.grants=0;}
    StateView view(const ActorRuntime& actor,const StateContext& context={}) const noexcept;
private:
    struct Slot {Controller controller;gamekit::action::Tags grants=0;uint64_t serial=0;};
    Slot body_,equipment_;
    GroupRules rules_;
    Slot& slot(ActionGroup group) noexcept{return group==ActionGroup::equipment?equipment_:body_;}
    const Slot& slot(ActionGroup group) const noexcept{return group==ActionGroup::equipment?equipment_:body_;}
    bool other_conflicts(ActionGroup group) const noexcept;
};
}
