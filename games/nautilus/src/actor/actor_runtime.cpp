#include "nautilus/actor/actor_runtime.hpp"
#include <stdexcept>
namespace nautilus {
bool ActorRuntime::start_action(const ActorCommand& command,double duration,const ActionRule& policy,gamekit::action::Tags tags) noexcept{
    // 旧角色或其他角色的命令不能驱动当前实例。
    return id!=0&&command.actor_id==id&&state.start(command,duration,policy,tags);
}
void ActorRuntime::set_mode(uint32_t next,double duration){
    // 行为切换由执行层调用；攻击、逃跑、死亡休眠均使用独立实例的动作时钟。
    state.reset();
    mode=next;
    if(next==NAUTILUS_IDLE||next==NAUTILUS_RETURN||next==NAUTILUS_REST){
        target_id=0;retaliation_origin.reset();pursuit={};
    }
    if(duration>0&&!start_action({npc_phase_base+next,target_id,{},id},duration,{},0))
        throw std::logic_error("NPC action timeline");
}
}
