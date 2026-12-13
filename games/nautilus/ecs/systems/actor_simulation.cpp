#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/business/simulation/motion.hpp"
#include <algorithm>
#include <array>
#include <span>
#include <stdexcept>
namespace nautilus {
namespace motion=business::simulation::motion;
namespace {
bool eligible(const ActorRuntime& a) noexcept {return a.present()&&a.behavior.mode!=NAUTILUS_REST;}

ActorMotionFacts motion_facts(const ActorRuntime& actor,const ActorMotionPort& port){
    return eligible(actor)&&port.facts&&(actor.control||actor.combat)?port.facts(port.user,actor):ActorMotionFacts{};
}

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
    return apply_motion(actor,actions,port,world,motion_facts(actor,port));
}
bool ActorSimulation::apply_motion(ActorRuntime& actor,ActionSystem& actions,const ActorMotionPort& port,
    const ActorWorldQuery& world,ActorMotionFacts facts){
    MotionAdapter adapter{actor,world,&port};
    auto input=actions.motion_input(actor,facts);
    return motion::step_motion(actor,input,actor.reaction.push,actor.control.get(),adapter.bind(),actions.spatial_rules(),motion_step_s);
}
void ActorSimulation::advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const ActorEffectPort& effects,bool approaching){
    if(!eligible(actor)||!actor.combat)return;
    actions.set_world_query(world);
    approaching=actions.prepare_weapon(actor,approaching);
    MotionAdapter adapter{actor,world};
    const auto port=adapter.bind();
    if(!approaching&&!actor.reaction.staggered())
        motion::prepare_facing(actor,actions.attack_motion_facts(actor),port,actions.spatial_rules(),motion_step_s);
    if(!actions.execution(actor).is_weapon()||actor.reaction.staggered())return;
    const auto tick=actions.advance_weapon(actor,motion_step_s,approaching);
    if(!approaching&&tick.serial==actor.action.state.body().serial())
        motion::finish_facing(actor,actions.attack_motion_facts(actor),port,actions.spatial_rules(),tick.previous,tick.elapsed);
    if(effects.commit)effects.commit(effects.user,actor,tick);
}
// 单角色预测只定位一次槽位，远端行供目标查询，不参与阶段遍历和玩家轮换。
struct ActorSimulation::Step {
    ActorWorld& actors;
    ActionSystem& actions;
    const ActorSimulationPorts& ports;
    std::optional<size_t> selected;
    std::span<const size_t> order;
    ActorStepExchange::Step exchange;
    static constexpr double dt=motion_step_s;

    template<class... C,class Fn>
    void each(Fn&& fn) const {
        if(selected)actors.visit_at<C...>(*selected,fn);
        else actors.each_indexed<C...>(fn);
    }
    template<class... C,class Fn>
    void ordered(Fn&& fn) const {
        if(order.empty())return each<C...>(fn);
        for(auto slot:order)actors.visit_at<C...>(slot,fn);
    }

    void tactical(){
        if(ports.collect_weapon_intents)ports.collect_weapon_intents(ports.user);
    }
    void prepare(){
        ordered<BehaviorState,ReactionState>([&](size_t,ActorRuntime& actor,BehaviorState& behavior,const ReactionState& reaction){
            if(behavior.mode==NAUTILUS_REST)return;
            actions.tick_actor_status(actor,dt);
            if(actor.control)actions.process_action_requests(actor,dt);
            if(actor.combat)actions.update_switch(actor,dt);
            actions.advance_innate(actor,dt);
            if(!(actions.status_rules().hit_stun_pauses&&reaction.staggered()))behavior.advance(dt);
        });
        // 重生按自然槽位顺序登记，结构解锁后由场景提交。
        each<BehaviorState,ReactionState>([&](size_t,ActorRuntime& actor,BehaviorState& behavior,ReactionState& reaction){
            if(behavior.mode!=NAUTILUS_REST)return;
            reaction.effects.advance(dt,nullptr,timed::hit_stun);behavior.advance(dt);
            if(!behavior.remaining_s&&ports.respawn)ports.respawn(ports.user,actor.id);
        });
    }
    void lightweight(){
        if(ports.collect_lightweight_intents)ports.collect_lightweight_intents(ports.user,dt);
    }
    void refresh(){
        if(ports.refresh_collision)ports.refresh_collision(ports.user);
    }
    void sample(){
        each<MotionState>([&](size_t index,const ActorRuntime& actor,const MotionState&){
            exchange.command(index,actor.id,motion_facts(actor,ports.motion));
        });
    }
    void move(){
        each<MotionState>([&](size_t index,ActorRuntime& actor,MotionState&){
            const auto facts=exchange.input(index,actor.id);
            const bool approaching=eligible(actor)&&apply_motion(actor,actions,ports.motion,ports.world,facts);
            exchange.motion(index,actor.id,approaching);
        });
    }
    void resolve(){
        ordered<ActionState,MotionState,ReactionState>([&](size_t index,ActorRuntime& actor,
            const ActionState& action,const MotionState& motion,const ReactionState& reaction){
            if(!eligible(actor))return;
            // 武器和冲撞共用全员运动屏障，效果只能由权威端口确认。
            const bool approaching=exchange.approaching(index,actor.id);
            const auto execution=actions.execution(actor);
            if(execution.kind!=AbilityKind::contact_charge){
                if(actor.combat)advance_weapon(actor,actions,ports.world,ports.effects,approaching);
                return;
            }
            if(execution.phase!=AbilityPhase::active||
                (actions.status_rules().hit_stun_pauses&&reaction.staggered()))return;
            if(ports.effects.contact&&ports.effects.contact(ports.effects.user,actor,execution.target))actions.finish_contact(actor);
            else if(motion.motion_feedback.source==MotionSource::action&&!motion.motion_feedback.moved)actions.finish_contact(actor,true);
            else if(action.state.body().complete())actions.finish_contact(actor);
        });
    }
    void projectiles(){
        if(ports.after_abilities)ports.after_abilities(ports.user,dt);
    }
    void settle(){
        if(ports.before_finish)ports.before_finish(ports.user,dt);
    }
    void finish(){
        each<AbilityRuntime>([&](size_t,ActorRuntime& actor,AbilityRuntime&){
            if(eligible(actor))actions.finish_ability(actor);
        });
    }

    void run(Profiler* profiler){
        enum class Phase {intent,action,roaming,environment,motion,contact,projectile,world,finish};
        struct System {
            Phase phase;
            Profiler::Phase profile;
            SystemAccess access;
            void (Step::*run)();
        };
        // 注册顺序即执行顺序。写集包含可读写的可选组件，场景服务由各端口独占。
        constexpr auto action=components<ActionState,AbilityRuntime,ActorInputState,ReactionState,MotionState>;
        constexpr auto combat=action|components<BehaviorState,AIState,CharacterState>;
        static constexpr std::array systems{
            System{Phase::intent,Profiler::npc,
                {components<ActorProfile,BehaviorState,MotionState,ReactionState,AbilityRuntime,SpawnState>,
                 components<AIState,ScheduleState,ActorInputState,ActionState>},&Step::tactical},
            System{Phase::action,Profiler::action,
                {components<ActorProfile>,combat},&Step::prepare},
            System{Phase::roaming,Profiler::npc,
                {components<ActorProfile,SpawnState,CharacterState,AbilityRuntime,ReactionState>,
                 components<AIState,ScheduleState,BehaviorState,MotionState,ActionState>},&Step::lightweight},
            System{Phase::environment,Profiler::spatial,{},&Step::refresh},
            System{Phase::environment,Profiler::movement,
                {components<BehaviorState,MotionState,AIState,ActorInputState,AbilityRuntime>,0},&Step::sample},
            System{Phase::motion,Profiler::movement,
                {components<ActorProfile,BehaviorState,CharacterState>,action},&Step::move},
            System{Phase::contact,Profiler::combat,
                {components<ActorProfile,SpawnState>,combat},&Step::resolve},
            System{Phase::projectile,Profiler::combat,
                {components<ActorProfile,SpawnState>,combat},&Step::projectiles},
            System{Phase::world,Profiler::world,{0,components<CharacterState>},&Step::settle},
            System{Phase::finish,Profiler::action,
                {components<ActorProfile,BehaviorState,CharacterState>,action},&Step::finish}
        };
        static_assert(std::ranges::is_sorted(systems,{},&System::phase));
        static_assert(valid_system_access(systems));
        for(const auto& system:systems){
            std::optional<Profiler::Scope> timer;
            if(profiler)timer.emplace(*profiler,system.profile);
            (this->*system.run)();
        }
    }
};

void ActorSimulation::step(ActorWorld& actors,ActionSystem& actions,const ActorSimulationPorts& ports,
    Profiler* profiler,std::optional<ActorId> only){
    if(!ports.motion.submit)throw std::invalid_argument("角色固定步缺少运动提交端口");
    const auto selected=only?actors.index_of(*only):std::nullopt;
    if(only&&!selected)return;
    const auto locked=actors.lock_structure();
    // 全部槽位校验通过才允许采集意图，避免第二次回调产生不同的结算顺序。
    order_.clear();
    if(!selected&&ports.ordered_slot){
        seen_.assign(actors.size(),0);
        order_.reserve(actors.size());
        for(size_t slot=0;slot<actors.size();++slot){
            const auto index=ports.ordered_slot(ports.user,slot);
            if(index>=actors.size()||seen_[index])throw std::invalid_argument("角色执行顺序不是有效排列");
            seen_[index]=1;
            order_.push_back(index);
        }
    }
    Step step{actors,actions,ports,selected,order_,exchange_.begin(actors,selected)};
    actions.set_world_query(ports.world);
    step.run(profiler);
}
}
