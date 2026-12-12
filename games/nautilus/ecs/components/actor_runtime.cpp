#include "nautilus/ecs/components/actor_runtime.hpp"
#include <stdexcept>
namespace nautilus {
std::optional<StateController> ActorRuntime::prepare_action(const ActorCommand& command,double duration,
    const ActionRule& policy,gamekit::action::Tags tags)const noexcept{
    if(!id||command.actor_id!=id)return std::nullopt;
    auto candidate=action.state;
    if(!candidate.start(command,duration,policy,tags))return std::nullopt;
    return candidate;
}

bool ActorRuntime::start_action(const ActorCommand& command,double duration,const ActionRule& policy,gamekit::action::Tags tags) noexcept{
    // 旧角色或其他角色的命令不能驱动当前实例。
    return id!=0&&command.actor_id==id&&action.state.start(command,duration,policy,tags);
}
void ActorRuntime::set_mode(uint32_t next,double duration){
    if(next!=NAUTILUS_IDLE&&next!=NAUTILUS_CHASE&&next!=NAUTILUS_RETURN&&next!=NAUTILUS_FLEE&&next!=NAUTILUS_REST)
        throw std::invalid_argument("behavior mode cannot be an ability phase");
    behavior={next,std::max(0.,duration)};
    if(next==NAUTILUS_IDLE||next==NAUTILUS_RETURN||next==NAUTILUS_REST){ai.target_id=0;ai.pursuit={};}
    if(next==NAUTILUS_REST){action.state.reset();action.innate_target=0;attack_motion={};autonomous_motion={};requested_launch_velocity.reset();jump_motion={};}
}
}
