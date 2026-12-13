#pragma once

#include "gamekit/actor/runtime.hpp"
#include "nautilus/ecs/components/ai.hpp"
#include "nautilus/ecs/components/actor_profile.hpp"
#include "nautilus/ecs/components/character.hpp"
#include "nautilus/ecs/components/lifecycle.hpp"
#include "nautilus/ecs/components/input.hpp"
#include "nautilus/ecs/components/action.hpp"
#include "nautilus/ecs/components/reaction.hpp"
#include "nautilus/ecs/components/ability_runtime.hpp"
#include "nautilus/ecs/components/motion.hpp"
#include <memory>
#include <stdexcept>

namespace nautilus {
using gamekit::actor::ControllerKind;

// 结构锁和版本由所属世界维护。未入表的候选行可独立装配。
struct ActorStructure {
    std::size_t borrows=0;
    std::uint64_t revision=0;
};

// 系统只借用组件内容，所有权变更由装配和步末提交入口完成。
template<class T,class Storage=std::unique_ptr<T>>
class ActorComponent {
    friend struct ActorRuntime;
    friend class ActorChanges;
    Storage value_{};
    ActorComponent()=default;
    explicit ActorComponent(Storage value):value_(std::move(value)){}
    ActorComponent(ActorComponent&&) noexcept=default;
    ActorComponent& operator=(ActorComponent&&) noexcept=default;
public:
    explicit operator bool()const noexcept{return bool(value_);}
    T* get() noexcept{return std::to_address(value_);}
    const T* get()const noexcept{return std::to_address(value_);}
    T* operator->() noexcept{return get();}
    const T* operator->()const noexcept{return get();}
    T& operator*() noexcept{return *value_;}
    const T& operator*()const noexcept{return *value_;}
};

// ActorWorld 的连续行。实体身份和控制权由 Actor 注册表维护。
struct ActorRuntime : gamekit::actor::Runtime, MotionState {
    ActorProfile profile;
    SpawnState spawn;
    BehaviorState behavior;
    ScheduleState schedule;
    AIState ai;
    ActionState action;
    ReactionState reaction;
    ActorComponent<CharacterState,CharacterState*> character;
    ActorComponent<ActorInputState> control;
    ActorComponent<AbilityRuntime> combat;

    ActorRuntime()=default;
    explicit ActorRuntime(ActorId identity,gamekit::actor::ControllerBinding binding={},CharacterState* resident=nullptr)
        :Runtime{identity,binding},character(resident){}
    uint64_t acting_player_id()const noexcept{return present()&&behavior.mode!=NAUTILUS_REST?controller().player_id:0;}
    uint64_t wallet_id()const noexcept{return character?character->wallet:0;}
    auto& collection()noexcept{return character?character->collection:transient_collection_;}
    uint32_t collection_mask()const noexcept{
        const auto& progress=character?character->collection:transient_collection_;
        return static_cast<uint32_t>(progress.capture().found);
    }
    auto& quickslots()noexcept{return character?character->quickslots:transient_quickslots_;}
    const auto& quickslots()const noexcept{return character?character->quickslots:transient_quickslots_;}
    void ensure_input(){ensure(control);}
    void ensure_ability(){ensure(combat);}
    std::optional<StateController> prepare_action(const ActorCommand& command,double duration,
        const ActionRule& policy,gamekit::action::Tags tags)const noexcept;
    bool start_action(const ActorCommand& command,double duration,const ActionRule& policy,gamekit::action::Tags tags) noexcept;
    void set_mode(uint32_t next,double duration=0);
    uint32_t presentation_mode()const noexcept{
        if(behavior.mode==NAUTILUS_REST)return behavior.mode;
        switch(action.state.body().id()){
            case innate_windup_action:return NAUTILUS_WINDUP;
            case innate_contact_action:return NAUTILUS_CHARGE;
            case innate_recovery_action:return NAUTILUS_RECOVER;
            case innate_interrupted_action:return NAUTILUS_STUNNED;
            default:return behavior.mode;
        }
    }
private:
    friend class ActorWorld;
    ActorStructure* structure_=nullptr;
    template<class T>
    void ensure(ActorComponent<T>& component){
        if(component)return;
        if(structure_&&structure_->borrows)throw std::logic_error("遍历期间不能装配组件");
        component.value_=std::make_unique<T>();
        if(structure_)++structure_->revision;
    }
    // NPC 和客户端预测无需持久角色域，使用同一访问接口的本地状态。
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> transient_quickslots_{};
    gamekit::objective::Discovery transient_collection_{collection_entries};
};
inline void report_action(ActorRuntime& actor,const ActorCommand& command,ActionRequestResult result,uint32_t phase=NAUTILUS_ACTION_REQUEST){
    if(!actor.control)return;
    const bool equipment=command.kind==actor_switch_command||(command.kind>=NAUTILUS_QUICKSLOT_1&&command.kind<=NAUTILUS_QUICKSLOT_4);
    const auto serial=equipment?actor.action.state.equipment().serial():actor.action.state.body().serial();
    actor.control->results_.push_back({command.kind,static_cast<uint32_t>(result.status),phase,command.locked_id,serial});
}
}
