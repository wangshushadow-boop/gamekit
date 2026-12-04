#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
// 游戏 C ABI 的只读快照和有界事件消费，不参与玩法决策。
GameSnapshot Game::snapshot() const {
    GameSnapshot result{};
    static_cast<nautilus_snapshot&>(result)=snapshot_header();
    result.actors.resize(result.actor_count);
    read_actors(result.actors);
    return result;
}
void Game::read_actors(std::span<nautilus_actor> out) const {
    for(size_t i=0;i<actors_.size();++i){
        const auto& a=actors_[i];const auto s=value(characters_.get_snapshot(a.id));
        out[i]={a.pose.p,a.pose.f,a.id,s.health,s.effective_attributes.max_health,s.effective_attributes.attack,a.kind,a.mode,0};
    }
}
nautilus_snapshot Game::snapshot_header() const {
    nautilus_snapshot out{};
    out.actor_count=static_cast<uint32_t>(actors_.size());out.equipment_mask=equipment_mask();
    out.rock=rock_;out.home=home_;out.radius=config_.radius;out.height=height_;out.swing=melee_step_m_>0||preparing_attack()?0.:attack_remaining();
    const auto* idle=entry_attack(inventory_system_.worn(0),false);
    out.swing_duration=attack_remaining()>0&&!preparing_attack()?attack_windup_+attack_recovery_:
        (idle?idle->windup_s+idle->active_s+idle->recovery_s:1.);
    out.dodge_phase=dodge_elapsed()<0?-1.:std::clamp(dodge_elapsed()/dodge_duration(),0.,1.);
    out.tick=tick_;out.friendship=friendship_;out.berries=berries();out.stance=stance_;out.message=message_;out.bush_count=static_cast<uint32_t>(bushes_.size());
    return out;
}
nautilus_attack_state Game::attack_state() const noexcept{
    nautilus_attack_state state{};
    state.player_action=player_action_mode();state.counter_left_s=counter_left_;state.guard_age_s=guard_age_;
    state.jump_charge_phase=std::clamp(jump_charge_s_/config_.jump_hold_max_s,0.,1.);
    if(dodge_elapsed()>=0)state.evade_direction=dodge_direction_;
    state.buffered=buffered_attack();state.dodge_buffered=buffered_dodge();
    state.debug=attack_debug_;state.last_debug=last_attack_debug_;
    if(attack_remaining()>0&&melee_target_)state.debug.target_distance_m=distance(actors_[0].pose.p,actors_[*melee_target_].pose.p);
    if(attack_remaining()>0)state.debug.attack_range_m=attack_range();
    if(attack_remaining()<=0||!attack_definition_)return state;
    state.serial=body_actions_.timeline.serial();state.combo_step=combo_step_;
    if(preparing_attack()){
        const auto* preview=attack_definition_;
        if(preparation_hold()+1e-9>=config_.attack_hold_threshold_s)if(const auto* heavy=entry_attack(inventory_system_.worn(0),true))preview=heavy;
        state.stage=melee_step_m_>0?NAUTILUS_ATTACK_APPROACH:(preparation_hold()+1e-9>=config_.attack_hold_threshold_s?NAUTILUS_ATTACK_CHARGE:NAUTILUS_ATTACK_PREPARE);
        state.gear=preview->gear;state.heavy=preview->heavy;state.cancel_actions=attack_cancel_mask();
        state.attack_charge_phase=std::clamp(preparation_hold()/(attack_gear_==NAUTILUS_GEAR_BOW+1?config_.bow_draw_s:config_.attack_charge_max_s),0.,1.);
        state.attack_prepare_fraction=preparation_fraction();
        std::copy(preview->id.begin(),preview->id.end(),state.action_id);
        std::copy(preview->animation.begin(),preview->animation.end(),state.animation);
        return state;
    }
    std::copy(attack_definition_->id.begin(),attack_definition_->id.end(),state.action_id);
    std::copy(attack_definition_->animation.begin(),attack_definition_->animation.end(),state.animation);
    state.duration_s=body_actions_.timeline.duration();state.windup_s=attack_windup_;
    state.active_s=attack_active_;state.gear=attack_gear_;state.heavy=attack_heavy_;state.counter=attack_counter_;
    state.elapsed_s=body_actions_.timeline.elapsed();
    if(melee_step_m_>0)state.stage=NAUTILUS_ATTACK_APPROACH;
    else if(state.elapsed_s<state.windup_s-1e-9)state.stage=NAUTILUS_ATTACK_WINDUP;
    else if(state.elapsed_s<state.windup_s+state.active_s-1e-9)state.stage=NAUTILUS_ATTACK_ACTIVE;
    else state.stage=NAUTILUS_ATTACK_RECOVERY;
    state.cancel_actions=attack_cancel_mask();
    return state;
}
uint32_t Game::read_impacts(std::span<nautilus_impact> out){return combat_system_.read_impacts(out);}
uint32_t Game::read_events(std::span<nautilus_event> out){
    uint32_t written=0;while(written<out.size()&&!events_.empty()){out[written++]=events_.front();events_.pop_front();}return written;
}
}
