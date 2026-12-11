#include "nautilus/actor/actor_simulation.hpp"
#include <algorithm>
#include <stdexcept>
namespace nautilus {
void ActorSimulation::advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const ActorEffectPort& effects,bool approaching){
    if(!MotionController::eligible(actor)||!actor.control||!actor.combat)return;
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
            if(actor.control&&actor.combat){
                actions.process_action_requests(actor,dt);
                actions.update_switch(actor,dt);
            }else if(!actions.advance_innate(actor,dt)&&!(actions.status_rules().hit_stun_pauses&&actor.status.staggered())){
                actor.advance_mode(dt);
            }
        });
        // 死亡休眠与重生时钟属于角色模拟，不再由 AI 控制器独立推进。
        for(auto& actor:actors)if(actor.present()&&actor.mode==NAUTILUS_REST){
            actor.status.tick_common(dt);actor.advance_mode(dt);
            if(!actor.mode_remaining()&&ports.respawn)ports.respawn(ports.user,actor);
        }
    });
    if(ports.collect_lightweight_intents)measure(Profiler::npc,[&]{ports.collect_lightweight_intents(ports.user,dt);});
    if(ports.refresh_collision)measure(Profiler::spatial,[&]{ports.refresh_collision(ports.user);});
    measure(Profiler::movement,[&]{
        visit(false,[&](ActorRuntime& actor,size_t index){approaching_[index]=MotionController::step(actor,actions,ports.motion,ports.world);});
    });
    measure(Profiler::combat,[&]{
        visit(true,[&](ActorRuntime& actor,size_t index){
            if(actor.control&&actor.combat){advance_weapon(actor,actions,ports.world,ports.effects,approaching_[index]!=0);return;}
            const auto execution=actions.execution(actor);
            if(execution.kind!=AbilityKind::contact_charge||execution.phase!=AbilityPhase::active||
                (actions.status_rules().hit_stun_pauses&&actor.status.staggered()))return;
            // 接触仅由权威场景端口确认；共享动作域消费实际运动/接触反馈。
            if(ports.effects.contact&&ports.effects.contact(ports.effects.user,actor,execution.target))actions.finish_contact(actor);
            else if(actor.motion_feedback.source==MotionSource::action&&!actor.motion_feedback.moved)actions.finish_contact(actor,true);
            else if(!actor.mode_remaining())actions.finish_contact(actor);
        });
        if(ports.after_abilities)ports.after_abilities(ports.user,dt);
    });
    if(ports.before_finish)ports.before_finish(ports.user,dt);
    measure(Profiler::action,[&]{visit(false,[&](ActorRuntime& actor,size_t){if(actor.control&&actor.combat)actions.finish_ability(actor);});});
}
}
