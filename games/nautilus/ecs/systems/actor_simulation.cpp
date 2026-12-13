#include "nautilus/ecs/systems/actor_simulation.hpp"
#include <stdexcept>
namespace nautilus {
namespace {
bool eligible(const ActorRuntime& a) noexcept {return a.present()&&a.behavior.mode!=NAUTILUS_REST;}

// 单角色预测只定位一次槽位，远端行供目标查询，不参与阶段遍历和玩家轮换。
struct StepRows {
    ActorWorld& actors;
    const ActorSimulationPorts& ports;
    std::optional<size_t> selected;

    template<class... C,class Fn>
    void each(Fn&& fn) const {
        if(selected)actors.visit_at<C...>(*selected,fn);
        else actors.each_indexed<C...>(fn);
    }
    template<class... C,class Fn>
    void ordered(Fn&& fn) const {
        if(selected||!ports.ordered_slot)return each<C...>(fn);
        for(size_t slot=0;slot<actors.size();++slot)
            actors.visit_at<C...>(ports.ordered_slot(ports.user,slot),fn);
    }
};

// 所有游戏和场景对象都停在此处。预测与权威用同一份运动输入和回写路径。
struct MotionAdapter {
    ActorRuntime& actor;
    const ActorWorldQuery& world;
    const ActorMotionPort* backend=nullptr;
    MotionPort bind(){
        MotionPort p;
        p.user=this;
        p.partial_world=world.partial_world;
        p.restore_idle_facing=actor.behavior.mode==NAUTILUS_IDLE;
        if(backend&&backend->adjust_speed)p.adjust_speed=[](void* u,Pose pose,double speed){
            auto& b=*static_cast<MotionAdapter*>(u)->backend;
            return b.adjust_speed(b.user,pose,speed);
        };
        if(backend&&backend->submit)p.submit=[](void* u,MotionBodyState&,const MotionStep& step,double dt){
            auto& a=*static_cast<MotionAdapter*>(u);
            return a.backend->submit(a.backend->user,a.actor,step,dt);
        };
        if(world.frame)p.frame=[](void* u){
            auto& a=*static_cast<MotionAdapter*>(u);
            return a.world.frame(a.world.user,a.actor);
        };
        if(world.target)p.target=[](void* u,uint64_t id){
            auto& a=*static_cast<MotionAdapter*>(u);
            return a.world.target(a.world.user,a.actor,id);
        };
        return p;
    }
};
}
bool ActorSimulation::advance_motion(ActorRuntime& actor,ActionSystem& actions,const ActorMotionPort& port,const ActorWorldQuery& world){
    if(!eligible(actor))return false;
    if(!port.submit)throw std::invalid_argument("运动阶段缺少提交端口");
    actions.set_world_query(world);
    const auto facts=port.facts&&(actor.control||actor.combat)?port.facts(port.user,actor):ActorMotionFacts{};
    MotionAdapter adapter{actor,world,&port};
    auto input=actions.motion_input(actor,facts);
    return step_motion(actor,input,actor.reaction.push,actor.control.get(),adapter.bind(),actions.spatial_rules(),motion_step_s);
}
void ActorSimulation::advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const ActorEffectPort& effects,bool approaching){
    if(!eligible(actor)||!actor.combat)return;
    actions.set_world_query(world);
    approaching=actions.prepare_weapon(actor,approaching);
    MotionAdapter adapter{actor,world};
    const auto port=adapter.bind();
    if(!approaching&&!actor.reaction.staggered())
        prepare_facing(actor,actions.attack_motion_facts(actor),port,actions.spatial_rules(),motion_step_s);
    if(!actions.execution(actor).is_weapon()||actor.reaction.staggered())return;
    const auto tick=actions.advance_weapon(actor,motion_step_s,approaching);
    if(!approaching&&tick.serial==actor.action.state.body().serial())
        finish_facing(actor,actions.attack_motion_facts(actor),port,actions.spatial_rules(),tick.previous,tick.elapsed);
    if(effects.commit)effects.commit(effects.user,actor,tick);
}
void ActorSimulation::step(ActorWorld& actors,ActionSystem& actions,const ActorSimulationPorts& ports,
    Profiler* profiler,std::optional<ActorId> only){
    // 在处理输入、消耗动作和推进世界之前拒绝不完整的固定步。
    if(!ports.motion.submit)throw std::invalid_argument("角色固定步缺少运动提交端口");
    const StepRows rows{actors,ports,only?actors.index_of(*only):std::nullopt};
    if(only&&!rows.selected)return;
    const auto locked=actors.lock_structure();
    constexpr double dt=motion_step_s;
    actions.set_world_query(ports.world);
    approaching_.resize(only?1:actors.size());
    const auto measure=[&](Profiler::Phase phase,auto&& run){
        if(profiler){Profiler::Scope timer(*profiler,phase);run();}
        else run();
    };
    // 全局阶段屏障：所有角色处理输入和换装后才刷新碰撞，所有角色移动后才结算攻击。
    measure(Profiler::action,[&]{
        rows.ordered<BehaviorState,ReactionState>([&](size_t,ActorRuntime& actor,BehaviorState& behavior,const ReactionState& reaction){
            if(behavior.mode==NAUTILUS_REST)return;
            actions.tick_actor_status(actor,dt);
            if(actor.control)actions.process_action_requests(actor,dt);
            if(actor.combat)actions.update_switch(actor,dt);
            actions.advance_innate(actor,dt);
            if(!(actions.status_rules().hit_stun_pauses&&reaction.staggered()))behavior.advance(dt);
        });
        // 死亡休眠与重生时钟属于角色模拟，不再由 AI 控制器独立推进。
        rows.each<BehaviorState,ReactionState>([&](size_t,ActorRuntime& actor,BehaviorState& behavior,ReactionState& reaction){
            if(behavior.mode!=NAUTILUS_REST)return;
            reaction.effects.advance(dt,nullptr,timed::hit_stun);behavior.advance(dt);
            if(!behavior.remaining_s&&ports.respawn)ports.respawn(ports.user,actor.id);
        });
    });
    if(ports.collect_lightweight_intents)measure(Profiler::npc,[&]{ports.collect_lightweight_intents(ports.user,dt);});
    if(ports.refresh_collision)measure(Profiler::spatial,[&]{ports.refresh_collision(ports.user);});
    measure(Profiler::movement,[&]{
        rows.each<MotionState>([&](size_t index,ActorRuntime& actor,MotionState&){
            approaching_[only?0:index]=advance_motion(actor,actions,ports.motion,ports.world);
        });
    });
    measure(Profiler::combat,[&]{
        rows.ordered<ActionState,MotionState,ReactionState>([&](size_t index,ActorRuntime& actor,
            const ActionState& action,const MotionState& motion,const ReactionState& reaction){
            if(!eligible(actor))return;
            const auto execution=actions.execution(actor);
            if(execution.kind!=AbilityKind::contact_charge){
                if(actor.combat)advance_weapon(actor,actions,ports.world,ports.effects,approaching_[only?0:index]!=0);
                return;
            }
            if(execution.phase!=AbilityPhase::active||
                (actions.status_rules().hit_stun_pauses&&reaction.staggered()))return;
            // 接触仅由权威场景端口确认；共享动作域消费实际运动/接触反馈。
            if(ports.effects.contact&&ports.effects.contact(ports.effects.user,actor,execution.target))actions.finish_contact(actor);
            else if(motion.motion_feedback.source==MotionSource::action&&!motion.motion_feedback.moved)actions.finish_contact(actor,true);
            else if(action.state.body().complete())actions.finish_contact(actor);
        });
        if(ports.after_abilities)ports.after_abilities(ports.user,dt);
    });
    if(ports.before_finish)ports.before_finish(ports.user,dt);
    measure(Profiler::action,[&]{
        rows.each<AbilityRuntime>([&](size_t,ActorRuntime& actor,AbilityRuntime&){
            if(eligible(actor))actions.finish_ability(actor);
        });
    });
}
}
