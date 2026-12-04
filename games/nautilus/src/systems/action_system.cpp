#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
// 角色状态来自现有权威数据及当前动作组，不保存会过期的标签副本。
gamekit::action::Tags ActionSystem::actor_tags(const ActorRuntime& actor) const noexcept{
    StateContext context;
    const auto gear=movement_attack_gear(actor);
    context.armed=preferred_attack_gear(actor)!=0;
    context.guard_capable=guard_gear(actor)!=0;
    context.projectile_capable=has_projectile(gear);
    context.guard_input=guard_requested(actor);
    if(actor.combat){
        const auto& combat=*actor.combat;
        const auto& timeline=actor.state.body().timeline;
        const bool dodge=timeline.id()==NAUTILUS_DODGE_FORWARD||timeline.id()==NAUTILUS_STEP_EVADE;
        context.dodge_invulnerable=dodge&&timeline.elapsed()<(timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_invulnerable_s:config_.dodge_invulnerable_s);
        const auto* action=combat.attack_definition_;
        const bool aiming=aim_requested(actor);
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
    }
    cancel_attack(actor);
    if(actor.control){actor.control->actions_.clear();actor.control->jump_charge_s_=0;actor.control->walk_forward_.reset();}
    actor.pending_item=0;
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
    return weapon_system_.range(actor.combat?actor.combat->attack_gear_:0);
}
std::optional<size_t> ActionSystem::melee_target_index(const ActorRuntime& actor)const noexcept{
    if(!actor.combat||!actor.combat->melee_target_)return {};
    return actors_.index_of(*actor.combat->melee_target_);
}
ResolvedBinding ActionSystem::guard_binding(const ActorRuntime& actor,bool requested_only)const noexcept{
    ResolvedBinding available{};
    for(auto channel:{InputChannel::primary,InputChannel::secondary}){
        const auto b=binding(actor,channel);
        if(b.kind!=BindingKind::guard)continue;
        if(actor.control&&(actor.control->flags_&input_flag(channel)))return b;
        if(!available.gear)available=b;
    }
    return requested_only?ResolvedBinding{}:available;
}
bool ActionSystem::aim_requested(const ActorRuntime& actor)const noexcept{
    if(!actor.control||guard_requested(actor))return false;
    for(auto channel:{InputChannel::primary,InputChannel::secondary}){
        const auto b=binding(actor,channel);
        if(b.kind==BindingKind::aim&&(actor.control->flags_&(input_flag(channel)|NAUTILUS_INPUT_BOW_AIM))&&
            b.gear==movement_attack_gear(actor))return true;
    }
    return false;
}
const AttackDefinition* ActionSystem::entry_attack(const ActorRuntime& actor,bool heavy,InputChannel channel)const noexcept{
    return ability_system_.resolve(actor.kind,weapon_system_.moveset_index(attack_gear(actor,channel)),heavy).attack;
}
bool ActionSystem::can_attack(ActorId source,ActorId target)const{
    if(!source||!target||source==target||!actors_.index_of(source)||!actors_.index_of(target))return false;
    const auto a=characters_.get_snapshot(source),b=characters_.get_snapshot(target);
    return a&&b&&a.value.alive&&b.value.alive&&hostile(a.value.faction,b.value.faction);
}
bool ActionSystem::request_attack(const ActorCommand& command){
    const auto source=actors_.index_of(command.actor_id);
    if(!source||!is_attack_command(command.kind))return false;
    auto& actor=actors_[*source];
    if(command.locked_id&&command.locked_id!=UINT64_MAX&&!can_attack(actor.id,command.locked_id))return false;
    const bool heavy=is_heavy_command(command.kind);const auto channel=attack_channel(command.kind);
    if(entry_attack(actor,heavy,channel)){
        actor.enable_weapon_control();
        return primary_action(actor,command.locked_id,heavy,channel);
    }
    return channel==InputChannel::primary&&!heavy&&!preferred_attack_gear(actor)&&start_innate(command);
}
bool ActionSystem::start_innate(const ActorCommand& command){
    const auto source=actors_.index_of(command.actor_id),target=actors_.index_of(command.locked_id);
    if(command.kind!=NAUTILUS_PRIMARY_ACTION||!source||!target||!can_attack(command.actor_id,command.locked_id))return false;
    auto& a=actors_[*source];const auto& b=actors_[*target];
    const auto* ability=ability_system_.resolve(a.kind,0,false).innate;
    if(preferred_attack_gear(a)||!ability||ability->hit_type!=HitType::contact_charge||a.mode==NAUTILUS_REST)return false;
    // 保持原反击规则：野兽受击后的前摇可重启；受击暂停仍由状态效果控制。
    if(distance(a.pose.p,b.pose.p)>.001)a.pose.f=toward(a.pose.p,b.pose.p);
    a.target_id=b.id;a.set_mode(NAUTILUS_WINDUP,config_.windup);
    effects_.say(effects_.user,NAUTILUS_BEAST_WINDUP);return true;
}
bool ActionSystem::any_attack_active()const noexcept{
    for(const auto& actor:actors_)if(actor.combat&&attack_remaining(actor)>0)return true;
    return false;
}
void ActionSystem::clear_definition_references()noexcept{
    for(auto& actor:actors_)if(actor.combat)actor.combat->attack_definition_=nullptr;
}
nautilus_attack_state ActionSystem::attack_state(const ActorRuntime& actor) const noexcept{
    nautilus_attack_state state{};
    if(!actor.control||!actor.combat)return state;
    state.player_action=player_action_mode(actor);state.counter_left_s=(*actor.combat).counter_left_;state.guard_age_s=(*actor.combat).guard_age_;
    state.jump_charge_phase=std::clamp((*actor.control).jump_charge_s_/config_.jump_hold_max_s,0.,1.);
    if(dodge_elapsed(actor)>=0)state.evade_direction=(*actor.control).dodge_direction_;
    state.buffered=buffered_attack(actor);state.dodge_buffered=buffered_dodge(actor);
    state.debug=(*actor.combat).attack_debug_;state.last_debug=(*actor.combat).last_attack_debug_;
    if(attack_remaining(actor)>0&&melee_target_index(actor))state.debug.target_distance_m=distance(actor.pose.p,actors_[*melee_target_index(actor)].pose.p);
    if(attack_remaining(actor)>0)state.debug.attack_range_m=attack_range(actor);
    if(attack_remaining(actor)<=0||!(*actor.combat).attack_definition_)return state;
    state.serial=actor.state.body().timeline.serial();state.combo_step=(*actor.combat).combo_step_;
    if(preparing_attack(actor)){
        const auto* preview=(*actor.combat).attack_definition_;
        if(preparation_hold(actor)+1e-9>=config_.attack_hold_threshold_s)if(const auto* heavy=entry_attack((*actor.combat).attack_gear_,true))preview=heavy;
        state.stage=(*actor.combat).melee_step_m_>0?NAUTILUS_ATTACK_APPROACH:(preparation_hold(actor)+1e-9>=config_.attack_hold_threshold_s?NAUTILUS_ATTACK_CHARGE:NAUTILUS_ATTACK_PREPARE);
        state.gear=(*actor.combat).attack_gear_;state.heavy=preview->heavy;state.cancel_actions=attack_cancel_mask(actor);
        state.attack_charge_phase=std::clamp(preparation_hold(actor)/(has_projectile((*actor.combat).attack_gear_)?projectile_draw((*actor.combat).attack_gear_):config_.attack_charge_max_s),0.,1.);
        state.attack_prepare_fraction=preparation_fraction(actor);
        std::copy(preview->id.begin(),preview->id.end(),state.action_id);
        const auto& attack=*weapon_system_.profile(state.gear).attack;
        const auto& animation=attack.projectile?attack.projectile->prepare_animation:preview->animation;
        std::copy(animation.begin(),animation.end(),state.animation);
        return state;
    }
    std::copy((*actor.combat).attack_definition_->id.begin(),(*actor.combat).attack_definition_->id.end(),state.action_id);
    std::copy((*actor.combat).attack_definition_->animation.begin(),(*actor.combat).attack_definition_->animation.end(),state.animation);
    state.duration_s=actor.state.body().timeline.duration();state.windup_s=(*actor.combat).attack_windup_;
    state.active_s=(*actor.combat).attack_active_;state.gear=(*actor.combat).attack_gear_;state.heavy=(*actor.combat).attack_heavy_;state.counter=(*actor.combat).attack_counter_;
    state.elapsed_s=actor.state.body().timeline.elapsed();
    if((*actor.combat).melee_step_m_>0)state.stage=NAUTILUS_ATTACK_APPROACH;
    else if(state.elapsed_s<state.windup_s-1e-9)state.stage=NAUTILUS_ATTACK_WINDUP;
    else if(state.elapsed_s<state.windup_s+state.active_s-1e-9)state.stage=NAUTILUS_ATTACK_ACTIVE;
    else state.stage=NAUTILUS_ATTACK_RECOVERY;
    state.cancel_actions=attack_cancel_mask(actor);
    return state;
}
void ActionSystem::tick_actor_status(ActorRuntime& actor,double dt) noexcept{
    actor.status.tick_common(dt);actor.status.tick_hit_stun(dt);
    actor.status.poise_damage=std::max(0.,actor.status.poise_damage-config_.poise_recovery_per_s*dt);
    if(actor.combat){auto& c=*actor.combat;c.counter_left_=std::max(0.,c.counter_left_-dt);c.stamina_regen_delay_=std::max(0.,c.stamina_regen_delay_-dt);}
}
bool ActionSystem::request_switch(ActorRuntime& actor,uint64_t item){
    if(!item||actor.mode==NAUTILUS_REST)return false;
    const auto gear=inventory_system_.item_gear_for(actor.id,item);
    if(!gear)return false;
    const auto slot=static_cast<uint32_t>(inventory_system_.gear_slot(gear-1));
    if(slot!=NAUTILUS_SLOT_MAIN_HAND&&slot!=NAUTILUS_SLOT_OFF_HAND)return false;
    actor.enable_weapon_control();
    actor.pending_item=item==inventory_system_.worn_item_for(actor.id,slot)?0:item;
    if(actor.pending_item)clear_attack_buffer(actor);
    start_switch(actor);return true;
}
void ActionSystem::start_switch(ActorRuntime& actor){
    if(!actor.pending_item||buffered_dodge(actor))return;
    if(actor.start_action({NAUTILUS_QUICKSLOT_1,0,{},actor.id},config_.weapon_switch_s,action_policies_.weapon_switch,actor_tags(actor))){
        actor.combat->switch_gear_=inventory_system_.item_gear_for(actor.id,actor.pending_item);
        clear_attack_input(actor);
    }
}
void ActionSystem::update_switch(ActorRuntime& actor,double dt){
    start_switch(actor);
    if(!switching(actor))return;
    auto& timeline=actor.state.equipment().timeline;
    const double previous=timeline.progress();timeline.advance(dt);
    if(previous<.5&&timeline.progress()>=.5&&actor.pending_item){
        const auto item=actor.pending_item;actor.pending_item=0;
        const auto gear=inventory_system_.item_gear_for(actor.id,item);
        const auto slot=gear?static_cast<int32_t>(inventory_system_.gear_slot(gear-1)):-1;
        const bool ok=slot>=0&&(item==inventory_system_.worn_item_for(actor.id,static_cast<uint32_t>(slot))||
            inventory_system_.equip_bag_item(actor.id,item,slot)==NAUTILUS_OK);
        if(actor.id==actors_.player().id)effects_.say(effects_.user,ok?NAUTILUS_TOOL_EQUIPPED:NAUTILUS_TRADE_REJECTED);
    }
    if(timeline.complete()){timeline.finish();actor.combat->switch_gear_=0;}
}
void ActionSystem::pause(){
    effects_.clear_weapon_request(effects_.user);player_actor().pending_item=0;if(switching())player_actor().state.equipment().timeline.cancel();
    combat_state().bow_sight_.reset();player_state().actions_.clear();player_actor().state.body().buffer.clear();player_state().walk_=player_state().steer_=0;player_state().walk_forward_.reset();player_state().movement_.reset();
    if(dodge_elapsed()>=0)player_actor().state.body().timeline.cancel();
    if(preparing_attack())cancel_attack();else clear_attack_input();
    player_state().flags_=0;combat_state().guard_held_=combat_state().perfect_guard_used_=false;combat_state().guard_age_=0;combat_state().guard_item_=0;player_state().jump_charge_s_=0;
    player_state().air_jump_press_=false;
    if(player_actor().stance_==NAUTILUS_DODGE||player_actor().stance_==NAUTILUS_STEP_DODGE||player_actor().stance_==NAUTILUS_GUARD)player_actor().stance_=NAUTILUS_WALK;
}
}
