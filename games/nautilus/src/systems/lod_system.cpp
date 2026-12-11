#include "nautilus/systems/npc_system.hpp"
#include <algorithm>
namespace nautilus {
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
    const uint32_t hz=actor.simulation_lod==0?(perception?step.scheduler.config().perception_hz:step.scheduler.config().decision_hz):
        actor.simulation_lod==1?(perception?c.near_perception_hz:c.near_decision_hz):(perception?c.far_perception_hz:c.far_decision_hz);
    const auto last=perception?actor.last_perception_tick:actor.last_decision_tick;
    // 若预算导致错过错峰时隙，下次执行必须补上，不能永久饥饿。
    return step.scheduler.due(step.tick,actor.id,hz)|| (last&&step.tick-last>=50/hz);
}
void NpcSystem::collect_lightweight_intents(NpcStep& step,double dt){
    const auto& c=step.significance.config();
    lod_counts_.fill(0);
    budget_.begin(c.max_far_updates,c.enabled?c.ai_budget_ms:0);
    const auto thresholds=step.significance.thresholds(step.config.radius,step.critical_m);
    // 在线玩家中选最近的观察点，避免访客附近的 NPC 被远景预算降级。
    observers_.clear();
    for(const auto& actor:step.actors)if(actor.player_controlled()||actor.character)observers_.push_back(actor.pose.p);
    for(size_t i=0;i<step.actors.size();++i){
        auto& a=step.actors[i];
        if(!a.ai_controlled())continue;
        const bool forced=a.mode!=NAUTILUS_IDLE||a.state.body().timeline.active()||a.state.equipment().timeline.active()||a.pending_item||a.status.staggered()||a.status.push_remaining_s>0||
            (step.effects.is_combat_focus&&step.effects.is_combat_focus(step.effects.user,a.id));
        const auto previous=a.simulation_lod;
        Vec3 nearest=observers_.empty()?a.pose.p:observers_.front();
        for(auto p:observers_)if(dot(p,a.pose.p)>dot(nearest,a.pose.p))nearest=p;
        a.simulation_lod=step.significance.classify(nearest,a.pose.p,thresholds,previous,forced);
        if(a.simulation_lod<previous){
            // 升级立即使用当前固定步，不补发远端旧移动，防止瞬移接敌。
            a.idle_steps=0;a.ai_goal_valid=false;a.ai_perceived=false;
            a.last_decision_tick=a.last_perception_tick=0;
        }
        ++lod_counts_[a.simulation_lod];
        collect_animal_intent(step,i,dt);
    }
}
}
