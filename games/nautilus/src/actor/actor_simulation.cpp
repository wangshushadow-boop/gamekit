#include "nautilus/actor/actor_simulation.hpp"
#include <algorithm>
#include <stdexcept>
namespace nautilus {
void ActorSimulation::advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const ActorEffectPort& effects,bool approaching){
    if(!MotionController::eligible(actor))return;
    approaching=MotionController::prepare_attack(actor,actions,world,approaching);
    if(!actions.execution(actor).is_weapon()||actor.status.staggered())return;
    const auto tick=actions.advance_weapon(actor,motion_step_s,approaching);
    MotionController::finish_attack(actor,actions,world,tick,approaching);
    if(effects.commit)effects.commit(effects.user,actor,tick);
}
void ActorSimulation::step(std::span<ActorRuntime> actors,ActionSystem& actions,const ActorSimulationPorts& ports,Profiler* profiler){
    constexpr double dt=motion_step_s;
    actions.set_world_query(ports.world);
    approaching_.resize(actors.size());
    std::fill(approaching_.begin(),approaching_.end(),0);
    const auto measure=[&](Profiler::Phase phase,auto&& run){
        if(profiler){Profiler::Scope timer(*profiler,phase);run();}
        else run();
    };
    const auto visit=[&](bool ordered,auto&& run){
        for(size_t slot=0;slot<actors.size();++slot){
            const size_t index=ordered&&ports.ordered_slot?ports.ordered_slot(ports.user,slot):slot;
            if(index>=actors.size())throw std::logic_error("actor step order");
            if(MotionController::eligible(actors[index]))run(actors[index],index);
        }
    };
    // 全局阶段屏障：所有角色处理输入和换装后才刷新碰撞，所有角色移动后才结算攻击。
    measure(Profiler::action,[&]{
        visit(true,[&](ActorRuntime& actor,size_t){
            actions.tick_actor_status(actor,dt);
            actions.process_action_requests(actor,dt);
            actions.update_switch(actor,dt);
        });
    });
    if(ports.refresh_collision)measure(Profiler::spatial,[&]{ports.refresh_collision(ports.user);});
    measure(Profiler::movement,[&]{
        visit(false,[&](ActorRuntime& actor,size_t index){approaching_[index]=MotionController::step(actor,actions,ports.motion,ports.world);});
    });
    measure(Profiler::combat,[&]{
        visit(true,[&](ActorRuntime& actor,size_t index){advance_weapon(actor,actions,ports.world,ports.effects,approaching_[index]!=0);});
        if(ports.after_abilities)ports.after_abilities(ports.user,dt);
    });
    if(ports.before_finish)ports.before_finish(ports.user,dt);
    measure(Profiler::action,[&]{visit(false,[&](ActorRuntime& actor,size_t){actions.finish_ability(actor);});});
}
}
