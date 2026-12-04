#include "nautilus/systems/action_system.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
// 角色状态来自现有权威数据及当前动作组，不保存会过期的标签副本。
gamekit::action::Tags ActionSystem::actor_tags(const ActorRuntime& actor) const noexcept{
    StateContext context;
    if(actor.id==player_actor().id){
        const auto main=inventory_system_.worn(0);
        context.armed=main!=0;
        context.guard_capable=weapon_system_.profile(inventory_system_.worn(1)).guard;
        context.projectile_capable=has_projectile(main);
        const auto elapsed=dodge_elapsed();
        context.dodge_invulnerable=elapsed>=0&&elapsed<dodge_invulnerability();
        const auto* action=combat_state().attack_definition_;
        const bool aiming=context.projectile_capable&&(player_state().flags_&NAUTILUS_INPUT_BOW_AIM);
        context.movement_restricted=actor.status.staggered()||
            (attack_remaining()>0&&combat_state().melee_step_m_<=0&&!aiming&&(!action||action->movement_scale<=0));
    }
    return actor.state.view(actor,context).tags();
}
gamekit::action::Tags ActionSystem::action_tags() const noexcept{return actor_tags(player_actor());}
ActionRule ActionSystem::attack_rule(const AttackDefinition& definition,bool preparing) const noexcept{
    auto rule=preparing?action_policies_.charge:action_policies_.attack;
    rule.required_tags|=definition.required_tags;
    rule.blocked_tags|=definition.blocked_tags;
    // 蓄力不提前获得正式攻击授予的无敌或霸体。
    if(!preparing)rule.granted_tags|=definition.granted_tags;
    return rule;
}
void ActionSystem::clear_actor_actions(ActorRuntime& actor){
    if(actor.id==player_actor().id){
        effects_.clear_weapon_request(effects_.user);
        cancel_attack();
        player_state().actions_.clear();
        player_state().jump_charge_s_=0;
        player_state().walk_forward_.reset();
    }
    actor.state.reset();
}
void ActionSystem::apply_guard_stun(double duration){
    auto& actor=player_actor();
    if(actor_tags(actor)&nautilus::action_tags::super_armor)return;
    actor.status.guard_stun=std::max(0.,duration);
    if(actor.status.guard_stun>0&&status_rules_.guard_stun_interrupts)
        clear_actor_actions(actor);
}
double ActionSystem::attack_range() const noexcept{
    return weapon_system_.range(combat_state().attack_gear_,config_,combat_rules_.normal_rule().range_m);
}
nautilus_attack_state ActionSystem::attack_state() const noexcept{
    nautilus_attack_state state{};
    state.player_action=player_action_mode();state.counter_left_s=combat_state().counter_left_;state.guard_age_s=combat_state().guard_age_;
    state.jump_charge_phase=std::clamp(player_state().jump_charge_s_/config_.jump_hold_max_s,0.,1.);
    if(dodge_elapsed()>=0)state.evade_direction=player_state().dodge_direction_;
    state.buffered=buffered_attack();state.dodge_buffered=buffered_dodge();
    state.debug=combat_state().attack_debug_;state.last_debug=combat_state().last_attack_debug_;
    if(attack_remaining()>0&&melee_target_index())state.debug.target_distance_m=distance(actors_[0].pose.p,actors_[*melee_target_index()].pose.p);
    if(attack_remaining()>0)state.debug.attack_range_m=attack_range();
    if(attack_remaining()<=0||!combat_state().attack_definition_)return state;
    state.serial=player_actor().state.body().timeline.serial();state.combo_step=combat_state().combo_step_;
    if(preparing_attack()){
        const auto* preview=combat_state().attack_definition_;
        if(preparation_hold()+1e-9>=config_.attack_hold_threshold_s)if(const auto* heavy=entry_attack(inventory_system_.worn(0),true))preview=heavy;
        state.stage=combat_state().melee_step_m_>0?NAUTILUS_ATTACK_APPROACH:(preparation_hold()+1e-9>=config_.attack_hold_threshold_s?NAUTILUS_ATTACK_CHARGE:NAUTILUS_ATTACK_PREPARE);
        state.gear=inventory_system_.worn(0);state.heavy=preview->heavy;state.cancel_actions=attack_cancel_mask();
        state.attack_charge_phase=std::clamp(preparation_hold()/(has_projectile(combat_state().attack_gear_)?projectile_draw(combat_state().attack_gear_):config_.attack_charge_max_s),0.,1.);
        state.attack_prepare_fraction=preparation_fraction();
        std::copy(preview->id.begin(),preview->id.end(),state.action_id);
        std::copy(preview->animation.begin(),preview->animation.end(),state.animation);
        return state;
    }
    std::copy(combat_state().attack_definition_->id.begin(),combat_state().attack_definition_->id.end(),state.action_id);
    std::copy(combat_state().attack_definition_->animation.begin(),combat_state().attack_definition_->animation.end(),state.animation);
    state.duration_s=player_actor().state.body().timeline.duration();state.windup_s=combat_state().attack_windup_;
    state.active_s=combat_state().attack_active_;state.gear=combat_state().attack_gear_;state.heavy=combat_state().attack_heavy_;state.counter=combat_state().attack_counter_;
    state.elapsed_s=player_actor().state.body().timeline.elapsed();
    if(combat_state().melee_step_m_>0)state.stage=NAUTILUS_ATTACK_APPROACH;
    else if(state.elapsed_s<state.windup_s-1e-9)state.stage=NAUTILUS_ATTACK_WINDUP;
    else if(state.elapsed_s<state.windup_s+state.active_s-1e-9)state.stage=NAUTILUS_ATTACK_ACTIVE;
    else state.stage=NAUTILUS_ATTACK_RECOVERY;
    state.cancel_actions=attack_cancel_mask();
    return state;
}
void ActionSystem::tick_player_status(double dt) noexcept{
    player_actor().status.tick_common(dt);player_actor().status.tick_hit_stun(dt);
    combat_state().counter_left_=std::max(0.,combat_state().counter_left_-dt);
    combat_state().stamina_regen_delay_=std::max(0.,combat_state().stamina_regen_delay_-dt);
}
void ActionSystem::pause(){
    effects_.clear_weapon_request(effects_.user);if(switching())player_actor().state.equipment().timeline.cancel();
    combat_state().bow_sight_.reset();player_state().actions_.clear();player_actor().state.body().buffer.clear();player_state().walk_=player_state().steer_=0;player_state().walk_forward_.reset();player_state().movement_.reset();
    if(dodge_elapsed()>=0)player_actor().state.body().timeline.cancel();
    if(preparing_attack())cancel_attack();else clear_attack_input();
    player_state().flags_=0;combat_state().guard_held_=combat_state().perfect_guard_used_=false;combat_state().guard_age_=0;player_state().jump_charge_s_=0;
    player_state().air_jump_press_=false;
    if(player_actor().stance_==NAUTILUS_DODGE||player_actor().stance_==NAUTILUS_STEP_DODGE||player_actor().stance_==NAUTILUS_GUARD)player_actor().stance_=NAUTILUS_WALK;
}
}
