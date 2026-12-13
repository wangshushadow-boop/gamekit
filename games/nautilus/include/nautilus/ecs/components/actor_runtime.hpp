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

namespace nautilus {
using gamekit::actor::ControllerKind;

// ActorWorld 的连续行。实体身份和控制权由 Actor 注册表维护。
struct ActorRuntime : gamekit::actor::Runtime, MotionState {
    ActorProfile profile;
    SpawnState spawn;
    BehaviorState behavior;
    ScheduleState schedule;
    AIState ai;
    ActionState action;
    ReactionState reaction;
    CharacterState* character=nullptr;
    std::unique_ptr<ActorInputState> control;
    std::unique_ptr<AbilityRuntime> combat;

    ActorRuntime()=default;
    explicit ActorRuntime(ActorId identity,gamekit::actor::ControllerBinding binding={}):Runtime{identity,binding}{}
    uint64_t acting_player_id()const noexcept{return present()&&behavior.mode!=NAUTILUS_REST?controller().player_id:0;}
    uint64_t wallet_id()const noexcept{return character?character->wallet:0;}
    auto& collection()noexcept{return character?character->collection:transient_collection_;}
    uint32_t collection_mask()const noexcept{
        const auto& progress=character?character->collection:transient_collection_;
        return static_cast<uint32_t>(progress.capture().found);
    }
    auto& quickslots()noexcept{return character?character->quickslots:transient_quickslots_;}
    const auto& quickslots()const noexcept{return character?character->quickslots:transient_quickslots_;}
    void ensure_input(){if(!control)control=std::make_unique<ActorInputState>();}
    void ensure_ability(){if(!combat)combat=std::make_unique<AbilityRuntime>();}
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
