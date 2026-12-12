#pragma once
#include "gamekit/action/action_groups.hpp"
#include "nautilus/actor/actor_command.hpp"
#include "nautilus/actor/state_tags.hpp"
#include <filesystem>
#include <optional>
#include <utility>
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
using gamekit::action::Conflict;
using gamekit::action::BufferMode;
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
    using Groups = gamekit::action::ActionGroups<ActorCommand, 2>;
public:
    using SlotSnapshot = Groups::SlotSnapshot;
    struct Snapshot {SlotSnapshot body,equipment;};
    StateController(){configure({});}
    Snapshot snapshot()const{
        const auto data=groups_.capture();
        return {data[0],data[1]};
    }
    bool restore(const Snapshot& data) {
        return !data.equipment.buffered && groups_.restore({data.body, data.equipment});
    }
    const gamekit::action::Timeline& body() const noexcept { return groups_.timeline(0); }
    const gamekit::action::Timeline& equipment() const noexcept { return groups_.timeline(1); }
    bool configure(GroupRules rules) noexcept { return groups_.exclude(0, 1, rules.body_equipment_exclusive); }

    Admission decide(const ActionRule& rule, gamekit::action::Tags tags, bool interruptible, BufferMode buffer) const noexcept {
        if (!(tags & action_tags::alive) || (tags & action_tags::dead)) return Admission::reject;
        return groups_.decide(index(rule.group), rule, tags, interruptible, buffer);
    }
    bool can_start(uint32_t action, double duration, const ActionRule& rule, gamekit::action::Tags tags) const noexcept {
        return groups_.can_start(index(rule.group), action, duration, rule, tags);
    }
    void advance(ActionGroup group, double dt, bool paused = false) noexcept { groups_.advance(index(group), dt, paused); }
    bool finish(ActionGroup group) noexcept { return groups_.finish(index(group)); }
    void cancel(ActionGroup group) noexcept { groups_.cancel(index(group)); }
    bool rewind(ActionGroup group, gamekit::action::Timeline::Snapshot point) noexcept {
        return groups_.rewind(index(group), point);
    }

    // 当前只有全身动作接受排队输入。装备请求由 pending_item 管理。
    const Groups::Entry* buffered_command() const noexcept { return groups_.peek(0); }
    bool buffer_command(ActorCommand command, gamekit::action::Priority priority) {
        return groups_.offer(0, std::move(command), priority);
    }
    std::optional<ActorCommand> take_command() { return groups_.take(0); }
    void clear_buffer() noexcept { groups_.clear_buffer(0); }
    gamekit::action::Tags granted_tags() const noexcept{return groups_.granted_tags();}
    void reset() noexcept{groups_.reset();}
    StateView view(const ActorRuntime& actor,const StateContext& context={}) const noexcept;
private:
    friend struct ActorRuntime;
    // 启动必须先由 ActorRuntime 核对命令归属。
    bool start(const ActorCommand& command, double duration, const ActionRule& rule, gamekit::action::Tags tags) noexcept {
        return groups_.start(index(rule.group), command.kind, duration, rule, tags, rule.granted_tags);
    }
    Groups groups_;
    static constexpr size_t index(ActionGroup group)noexcept{
        return group==ActionGroup::body?0:group==ActionGroup::equipment?1:2;
    }
};
}
