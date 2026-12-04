#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
// 角色状态来自现有权威数据及当前动作组，不保存会过期的标签副本。
gamekit::action::Tags ActionSystem::actor_tags(const ActorRuntime& actor) const noexcept{
    StateContext context;
    const auto main=worn(actor,0);
    context.armed=main!=0;
    context.guard_capable=weapon_system_.profile(worn(actor,1)).guard;
    context.projectile_capable=has_projectile(main);
    if(actor.combat){
        const auto& combat=*actor.combat;
        const auto& timeline=actor.state.body().timeline;
        const bool dodge=timeline.id()==NAUTILUS_DODGE_FORWARD||timeline.id()==NAUTILUS_STEP_EVADE;
        context.dodge_invulnerable=dodge&&timeline.elapsed()<(timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_invulnerable_s:config_.dodge_invulnerable_s);
        const auto* action=combat.attack_definition_;
        const bool aiming=context.projectile_capable&&actor.control&&(actor.control->flags_&NAUTILUS_INPUT_BOW_AIM);
        context.movement_restricted=actor.status.staggered()||
            (attack_remaining(actor)>0&&combat.melee_step_m_<=0&&!aiming&&(!action||action->movement_scale<=0));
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
    else cancel_attack(actor);
    actor.state.reset();
}
void ActionSystem::apply_guard_stun(ActorRuntime& actor,double duration){
    if(actor_tags(actor)&nautilus::action_tags::super_armor)return;
    actor.status.guard_stun=std::max(0.,duration);
    if(actor.status.guard_stun>0&&status_rules_.guard_stun_interrupts)
        clear_actor_actions(actor);
}
double ActionSystem::attack_range() const noexcept{
    return attack_range(player_actor());
}
double ActionSystem::attack_range(const ActorRuntime& actor)const noexcept{
    return weapon_system_.range(actor.combat?actor.combat->attack_gear_:0,config_,combat_rules_.normal_rule().range_m);
}
std::optional<size_t> ActionSystem::melee_target_index(const ActorRuntime& actor)const noexcept{
    if(!actor.combat||!actor.combat->melee_target_)return {};
    return actors_.index_of(*actor.combat->melee_target_);
}
const AttackDefinition* ActionSystem::entry_attack(const ActorRuntime& actor,bool heavy)const noexcept{
    return ability_system_.resolve(actor.kind,weapon_system_.profile(worn(actor,0)).moveset_index,heavy).attack;
}
bool ActionSystem::can_attack(ActorId source,ActorId target)const{
    if(!source||!target||source==target||!actors_.index_of(source)||!actors_.index_of(target))return false;
    const auto a=characters_.get_snapshot(source),b=characters_.get_snapshot(target);
    return a&&b&&a.value.alive&&b.value.alive&&hostile(a.value.faction,b.value.faction);
}
bool ActionSystem::request_attack(const ActorCommand& command){
    const auto source=actors_.index_of(command.actor_id);
    if(!source||(command.kind!=NAUTILUS_PRIMARY_ACTION&&command.kind!=NAUTILUS_HEAVY_ATTACK))return false;
    auto& actor=actors_[*source];
    if(command.locked_id&&command.locked_id!=UINT64_MAX&&!can_attack(actor.id,command.locked_id))return false;
    const bool heavy=command.kind==NAUTILUS_HEAVY_ATTACK;
    if(const auto* definition=entry_attack(actor,heavy)){
        if(!actor.combat)actor.combat=std::make_unique<CombatState>();
        const auto& current=*actor.combat;
        if(attack_remaining(actor)>0){
            if(!attack_rule(*definition).permits(actor_tags(actor))||!current.attack_definition_||
               current.attack_definition_->buffer_s<=0||attack_remaining(actor)>current.attack_definition_->buffer_s+1e-9)return false;
            actor.state.body().buffer.offer(command,action_policies_.attack.priority);
            return true;
        }
        return start_weapon_attack(actor,*definition,command.locked_id,1);
    }
    return !heavy&&start_innate(command);
}
bool ActionSystem::start_innate(const ActorCommand& command){
    const auto source=actors_.index_of(command.actor_id),target=actors_.index_of(command.locked_id);
    if(command.kind!=NAUTILUS_PRIMARY_ACTION||!source||!target||!can_attack(command.actor_id,command.locked_id))return false;
    auto& a=actors_[*source];const auto& b=actors_[*target];
    const auto* ability=ability_system_.resolve(a.kind,0,false).innate;
    if(worn(a,0)||!ability||ability->hit_type!=HitType::contact_charge||a.mode==NAUTILUS_REST)return false;
    // 保持原反击规则：野兽受击后的前摇可重启；受击暂停仍由状态效果控制。
    if(distance(a.pose.p,b.pose.p)>.001)a.pose.f=toward(a.pose.p,b.pose.p);
    a.target_id=b.id;a.set_mode(NAUTILUS_WINDUP,config_.windup);
    effects_.say(effects_.user,NAUTILUS_BEAST_WINDUP);return true;
}
void ActionSystem::cancel_attack(ActorRuntime& actor)noexcept{
    if(actor.control){cancel_attack();return;}
    if(!actor.combat)return;
    auto& c=*actor.combat;
    if(actor.state.body().timeline.id()==NAUTILUS_PRIMARY_ACTION)actor.state.body().timeline.cancel();
    actor.state.body().buffer.clear();
    c.attack_definition_=nullptr;c.projectile_target_=0;c.melee_target_.reset();c.gather_target_.reset();c.attack_hits_.clear();
    c.melee_step_m_=0;c.attack_resolved_=true;c.attack_landed_=false;
    if(c.attack_debug_.status==NAUTILUS_DEBUG_RUNNING)c.attack_debug_.status=NAUTILUS_DEBUG_CANCELLED;
    c.last_attack_debug_=c.attack_debug_;
}
bool ActionSystem::any_attack_active()const noexcept{
    for(const auto& actor:actors_)if(actor.combat&&attack_remaining(actor)>0)return true;
    return false;
}
void ActionSystem::clear_definition_references()noexcept{
    for(auto& actor:actors_)if(actor.combat)actor.combat->attack_definition_=nullptr;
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
