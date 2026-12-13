#include "nautilus/ecs/systems/npc_system.hpp"
namespace nautilus {
NpcSystem::FarUpdateBudget::FarUpdateBudget(const LodConfig& config)
    :budget_(config.max_far_updates,config.enabled?config.ai_budget_ms:0){
    if(config.enabled&&config.ai_budget_ms>0)start_=std::chrono::steady_clock::now();
}
bool NpcSystem::FarUpdateBudget::admit(bool overdue) noexcept {
    double elapsed_ms=0;
    if(!overdue&&start_)
        elapsed_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-*start_).count();
    return budget_.admit(elapsed_ms,overdue);
}
nautilus_lod_state NpcSystem::lod_state(const SignificanceSystem& significance)const noexcept{
    const auto& c=significance.config();
    nautilus_lod_state out{};
    for(size_t i=0;i<lod_counts_.size();++i)out.counts[i]=lod_counts_[i];
    out.far_updates=far_updates_;out.far_deferred=far_deferred_;
    out.animation_enabled=c.animation_enabled;out.animation_near_hz=c.animation_near_hz;out.animation_far_hz=c.animation_far_hz;
    out.animation_near_m=c.animation_near_m;out.animation_far_m=c.animation_far_m;out.animation_hysteresis_m=c.animation_hysteresis_m;out.animation_budget_ms=c.animation_budget_ms;
    return out;
}
bool NpcSystem::due(const NpcStep& step,const ActorRuntime& actor,bool perception)const noexcept{
    if(!step.scheduler.config().staggered_ai)return true;
    if(!step.significance.config().enabled)return perception?step.scheduler.perception(step.tick,actor.id):step.scheduler.decision(step.tick,actor.id);
    const auto& c=step.significance.config();
    const auto& base=step.scheduler.config();
    using gamekit::significance::UpdateRates;
    const auto rates=perception?UpdateRates{base.perception_hz,c.near_perception_hz,c.far_perception_hz}
                               :UpdateRates{base.decision_hz,c.near_decision_hz,c.far_decision_hz};
    const auto hz=rates.recommended_hz(static_cast<gamekit::significance::Level>(actor.schedule.simulation_lod));
    const auto last=perception?actor.schedule.last_perception_tick:actor.schedule.last_decision_tick;
    // 若预算导致错过错峰时隙，下次执行必须补上，不能永久饥饿。
    return step.scheduler.due(step.tick,actor.id,hz)|| (last&&step.tick-last>=simulation_hz/hz);
}
void NpcSystem::collect_lightweight_intents(NpcStep& step,double dt){
    const auto& c=step.significance.config();
    lod_counts_.fill(0);
    FarUpdateBudget updates(c);
    const auto thresholds=step.significance.thresholds(step.critical_m);
    // 每位观察者只影响最远退出距离内的角色。无观察者的独立实例保留全速模拟。
    const auto observers=step.spatial.observers();
    observer_distances_.assign(step.actors.size(),{});
    if(c.enabled)for(auto slot:observers){
        const auto p=step.actors[slot].pose.p;
        for(auto i:step.spatial.actors_near(p,thresholds.query_radius(),step.actors.size())){
            observer_distances_[i].observe(step.spatial.distance(p,step.actors[i].pose.p));
        }
    }
    step.actors.each_indexed<AIState>([&](size_t i,ActorRuntime& a,AIState& ai){
        const bool forced=a.behavior.mode!=NAUTILUS_IDLE||a.action.state.body().active()||a.action.state.equipment().active()||a.action.pending_item||a.reaction.staggered()||a.reaction.push.push_remaining_s>0||
            (step.effects.is_combat_focus&&step.effects.is_combat_focus(step.effects.user,a.id));
        const auto previous=a.schedule.simulation_lod;
        a.schedule.simulation_lod=step.significance.classify(observer_distances_[i].nearest(),thresholds,previous,
                                                  forced||observers.empty());
        if(a.schedule.simulation_lod<previous){
            // 升级立即使用当前固定步，不补发远端旧移动，防止瞬移接敌。
            a.schedule.idle_steps=0;ai.goal_valid=false;ai.perceived=false;
            a.schedule.last_decision_tick=a.schedule.last_perception_tick=0;
        }
        ++lod_counts_[a.schedule.simulation_lod];
        collect_roaming_intent(step,i,dt,updates);
    });
}
}
