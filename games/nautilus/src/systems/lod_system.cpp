#include "nautilus/nautilus_game.hpp"
#include <algorithm>
namespace nautilus {
nautilus_lod_state Game::lod_state()const noexcept{
    const auto& c=significance_.config();
    nautilus_lod_state out{};
    for(size_t i=0;i<lod_counts_.size();++i)out.counts[i]=lod_counts_[i];
    out.far_updates=far_updates_;out.far_deferred=far_deferred_;
    out.animation_enabled=c.animation_enabled;out.animation_near_hz=c.animation_near_hz;out.animation_far_hz=c.animation_far_hz;
    out.animation_near_m=c.animation_near_m;out.animation_far_m=c.animation_far_m;out.animation_hysteresis_m=c.animation_hysteresis_m;out.animation_budget_ms=c.animation_budget_ms;
    return out;
}
bool Game::npc_due(const ActorRuntime& actor,bool perception)const noexcept{
    if(!scheduler_.config().staggered_ai)return true;
    if(!significance_.config().enabled)return perception?scheduler_.perception(tick_,actor.id):scheduler_.decision(tick_,actor.id);
    const auto& c=significance_.config();
    const uint32_t hz=actor.simulation_lod==0?(perception?scheduler_.config().perception_hz:scheduler_.config().decision_hz):
        actor.simulation_lod==1?(perception?c.near_perception_hz:c.near_decision_hz):(perception?c.far_perception_hz:c.far_decision_hz);
    const auto last=perception?actor.last_perception_tick:actor.last_decision_tick;
    // 若预算导致错过错峰时隙，下次执行必须补上，不能永久饥饿。
    return scheduler_.due(tick_,actor.id,hz)|| (last&&tick_-last>=50/hz);
}
void Game::update_npcs(double dt){
    const auto& c=significance_.config();
    lod_counts_.fill(0);
    ai_budget_.begin(c.max_far_updates,c.enabled?c.ai_budget_ms:0);
    double critical=std::max({config_.reach,config_.melee_assist_range_m,config_.beast_alert_range_m,config_.bow_range_m});
    for(uint32_t gear=1;gear<=NAUTILUS_GEAR_COUNT;++gear)
        critical=std::max(critical,weapon_system_.range(gear,config_,combat_system_.normal_rule().range_m));
    critical+=2; // 接近安全范围前提升；飞行箭矢期间保守保持全场逐步更新
    const auto thresholds=significance_.thresholds(config_.radius,critical);
    const auto melee=melee_target_index();
    for(size_t i=1;i<actors_.size();++i){
        auto& a=actors_[i];
        const bool forced=a.mode!=NAUTILUS_IDLE||a.status.staggered()||a.status.push_remaining_s>0||
            a.id==focus_actor_||(melee&&*melee==i)||a.id==combat_state().attack_press_target_||!arrows_.empty();
        const auto previous=a.simulation_lod;
        a.simulation_lod=significance_.classify(player_actor().pose.p,a.pose.p,thresholds,previous,forced);
        if(a.simulation_lod<previous){
            // 升级立即使用当前固定步，不补发远端旧移动，防止瞬移接敌。
            a.idle_steps=0;a.ai_goal_valid=false;a.ai_perceived=false;
            a.last_decision_tick=a.last_perception_tick=0;
        }
        ++lod_counts_[a.simulation_lod];
        update_animal(i,dt);
    }
}
}
