#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
// 角色状态来自现有权威数据及当前动作组，不保存会过期的标签副本。
gamekit::action::Tags ActionSystem::actor_tags(const ActorRuntime& actor) const noexcept{
    StateContext context;
    context.armed=preferred_attack_gear(actor)!=0;
    context.guard_capable=guard_gear(actor)!=0;
    // 标签表达当前全部可用能力，而不是偏好的主攻通道，保持 AI 预览与执行准入一致。
    context.projectile_capable=has_projectile(attack_gear(actor,InputChannel::primary))||has_projectile(attack_gear(actor,InputChannel::secondary));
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
    const bool innate=execution(actor).kind==AbilityKind::contact_charge;
    cancel_attack(actor);stop_sustained(actor);
    if(innate)actor.set_mode(NAUTILUS_IDLE);
    if(actor.control){actor.control->actions_.clear();actor.control->jump_charge_s_=0;actor.control->walk_forward_.reset();}
    actor.pending_item=0;
    actor.state.reset();
}
void ActionSystem::apply_guard_stun(ActorRuntime& actor,double duration){
    if(actor_tags(actor)&nautilus::action_tags::super_armor)return;
    actor.status.guard_stun=std::max(0.,duration);
    if(actor.status.guard_stun>0&&status_rules_.guard_stun_interrupts){
        // 普通格挡硬直取消攻击/换装，但不重新开启已消耗的完美格挡窗口。
        const auto guard=actor.combat?actor.combat->sustained:SustainedAbility{};
        clear_actor_actions(actor);
        if(actor.combat&&guard.kind==AbilityKind::guard){actor.combat->sustained=guard;actor.stance_=NAUTILUS_GUARD;}
    }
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
bool ActionSystem::request_ability(const AbilityRequest& request){
    const auto source=actors_.index_of(request.actor);
    if(!source)return false;
    auto& actor=actors_[*source];
    if(actor.mode==NAUTILUS_REST)return false;
    // 松键只消费本角色当前按住的通道；目标消失时也必须允许取消蓄力。
    if(request.intent==AbilityIntent::release)return actor.combat&&attack_release(actor,request.channel);
    if(request.intent==AbilityIntent::cancel_prepare){
        if(!actor.combat)return false;
        if(preparing_attack(actor)){cancel_attack(actor);return true;}
        if(actor.combat->attack_input_held_){clear_attack_input(actor);return true;}
        return false; // 已提交的正式攻击只能走原有取消窗口
    }
    if(request.intent==AbilityIntent::gather){
        // 直接采集是原有世界交互能力，无武器要求；同样经过存活、落地、动作互斥门禁。
        if((request.resource_kind!=NAUTILUS_WOOD&&request.resource_kind!=NAUTILUS_STONE)||
            actor.id!=player_actor().id||!actor.combat||attack_remaining(actor)>0||dodge_elapsed(actor)>=0||
            switching(actor)||!action_policies_.attack.permits(actor_tags(actor)))return false;
        effects_.execute(effects_.user,{AbilityEffectKind::gather_resource,actor.id,0,0.,request.resource_kind});
        return true;
    }
    if(request.target&&request.target!=UINT64_MAX&&!can_attack(actor.id,request.target))return false;
    if(entry_attack(actor,request.intent==AbilityIntent::activate&&request.heavy,request.channel)){
        actor.enable_weapon_control();
        if(request.intent==AbilityIntent::press)return attack_press(actor,request.target,request.channel);
        return primary_action(actor,request.target,request.heavy,request.channel);
    }
    return request.intent==AbilityIntent::activate&&request.channel==InputChannel::primary&&!request.heavy&&
        !preferred_attack_gear(actor)&&start_innate(request);
}
bool ActionSystem::start_innate(const AbilityRequest& request){
    const auto source=actors_.index_of(request.actor),target=actors_.index_of(request.target);
    if(!source||!target||!can_attack(request.actor,request.target))return false;
    auto& a=actors_[*source];const auto& b=actors_[*target];
    const auto* ability=ability_system_.resolve(a.kind,0,false).innate;
    if(a.control||preferred_attack_gear(a)||!ability||ability->hit_type!=HitType::contact_charge||
       !(actor_tags(a)&action_tags::alive)||a.mode==NAUTILUS_REST)return false;
    // 保留受击反击：可以建立准备状态，硬直期间由能力推进门禁暂停。
    if(distance(a.pose.p,b.pose.p)>.001)a.pose.f=toward(a.pose.p,b.pose.p);
    a.target_id=b.id;a.set_mode(NAUTILUS_WINDUP,config_.windup);
    effects_.say(effects_.user,NAUTILUS_BEAST_WINDUP);return true;
}
AbilityExecution ActionSystem::execution(const ActorRuntime& actor)const noexcept{
    if(!actor.id||actor.mode==NAUTILUS_REST)return {};
    if(!actor.control&&actor.state.body().timeline.id()==npc_phase_base+actor.mode&&ability_system_.resolve(actor.kind,0,false).innate){
        switch(actor.mode){
            case NAUTILUS_WINDUP:return {AbilityKind::contact_charge,AbilityPhase::windup,0,0,actor.target_id};
            case NAUTILUS_CHARGE:return {AbilityKind::contact_charge,AbilityPhase::active,0,0,actor.target_id};
            case NAUTILUS_RECOVER:return {AbilityKind::contact_charge,AbilityPhase::recovery,0,0,actor.target_id};
            case NAUTILUS_STUNNED:return {AbilityKind::contact_charge,AbilityPhase::interrupted,0,0,actor.target_id};
            default:break;
        }
    }
    if(!actor.combat)return {};
    const auto& c=*actor.combat;const auto& timeline=actor.state.body().timeline;
    if(timeline.id()==NAUTILUS_ATTACK_PRESS||timeline.id()==NAUTILUS_PRIMARY_ACTION){
        const auto kind=has_projectile(c.attack_gear_)?AbilityKind::projectile:c.gather_target_?AbilityKind::gather:AbilityKind::melee;
        const auto phase=c.melee_step_m_>0?AbilityPhase::approach:timeline.id()==NAUTILUS_ATTACK_PRESS?AbilityPhase::prepare:
            timeline.elapsed()<c.attack_windup_-1e-9?AbilityPhase::windup:
            timeline.elapsed()<c.attack_windup_+c.attack_active_-1e-9?AbilityPhase::active:AbilityPhase::recovery;
        return {kind,phase,c.attack_gear_,c.attack_item_,c.melee_target_.value_or(c.projectile_target_?c.projectile_target_:c.attack_press_target_)};
    }
    const auto& held=c.sustained;
    if(held.kind!=AbilityKind::none)return {held.kind,AbilityPhase::sustained,held.gear,held.item,0};
    return {};
}
double ActionSystem::threat_range(const ActorRuntime& actor)const noexcept{
    const auto active=execution(actor);
    if(active.kind==AbilityKind::contact_charge){
        const auto* ability=ability_system_.resolve(actor.kind,0,false).innate;
        return ability?std::max(config_.beast_charge_start_m,ability->contact_range_m+config_.charge_speed*ability->active_s):0.;
    }
    if(active.kind==AbilityKind::melee||active.kind==AbilityKind::projectile)return weapon_system_.range(active.gear);
    return 0.;
}
AbilityOptions ActionSystem::ability_options(const ActorRuntime& actor,uint64_t preview_item)const{
    AbilityOptions result;
    const auto stats=characters_.get_snapshot(actor.id);
    if(!stats||!stats.value.alive||actor.mode==NAUTILUS_REST)return result;
    result.stamina=stats.value.stamina;result.execution=execution(actor);result.threat_range_m=threat_range(actor);
    result.busy=actor.state.body().timeline.active()||actor.state.equipment().timeline.active()||actor.pending_item;
    if(actor.combat){
        const auto& c=*actor.combat;
        result.holding=c.attack_input_held_;result.awaiting_commit=c.attack_release_pending_;
        result.held_channel=c.attack_input_channel_;result.held_item=c.attack_input_item_;
        result.held_target=c.attack_press_target_;result.held_s=c.attack_hold_s_;
        result.held_range_m=weapon_system_.range(c.attack_gear_);
    }
    auto tags=actor_tags(actor);
    // 预测下一条意图时，旧 AI 防御输入可释放；不删除硬直、空中等客观标签。
    tags&=~action_tags::guard_input;
    result.can_switch=!result.busy&&!result.holding&&!buffered_dodge(actor)&&action_policies_.weapon_switch.permits(tags);
    result.evade_cost=config_.step_dodge_stamina;
    result.can_evade=action_policies_.evade.permits(tags)&&result.stamina+1e-6>=result.evade_cost;
    result.can_cancel_guard=can_cancel_attack(actor,NAUTILUS_CANCEL_GUARD)&&!buffered_dodge(actor);
    result.can_cancel_evade=can_cancel_attack(actor,NAUTILUS_CANCEL_DODGE)&&!buffered_dodge(actor);
    std::array<uint32_t,2> gear{worn(actor,0),worn(actor,1)};
    std::array<uint64_t,2> items{inventory_system_.worn_item_for(actor.id,0),inventory_system_.worn_item_for(actor.id,1)};
    if(preview_item){
        const auto next=inventory_system_.item_gear_for(actor.id,preview_item);
        if(!next)return {};
        const auto slot=static_cast<size_t>(inventory_system_.gear_slot(next-1));
        if(slot>=gear.size()||items[slot]==preview_item)return {};
        gear[slot]=next;items[slot]=preview_item;
    }
    // 能力标签按预览穿戴重新推导，其他准入标签保持真实。
    tags&=~(action_tags::armed|action_tags::guard_capable|action_tags::projectile_capable);
    std::array<ResolvedBinding,2> bindings{weapon_system_.binding(gear[0],gear[1],InputChannel::primary),
        weapon_system_.binding(gear[0],gear[1],InputChannel::secondary)};
    for(const auto& b:bindings){
        if(b.kind==BindingKind::attack){tags|=action_tags::armed;if(has_projectile(b.gear))tags|=action_tags::projectile_capable;}
        if(b.kind==BindingKind::guard)tags|=action_tags::guard_capable;
    }
    for(size_t i=0;i<bindings.size();++i){
        const auto b=bindings[i];const auto channel=static_cast<InputChannel>(i);
        if(!b.gear||!items[b.slot])continue;
        if(b.kind==BindingKind::attack){
            const bool projectile=has_projectile(b.gear);
            const auto* light=ability_system_.resolve(actor.kind,weapon_system_.moveset_index(b.gear),false).attack;
            for(size_t h=0;h<2;++h){
                const auto* d=ability_system_.resolve(actor.kind,weapon_system_.moveset_index(b.gear),h!=0).attack;
                if(!d||!light)continue;
                auto& option=result.attacks[2*i+h];
                option.gear=b.gear;option.item=items[b.slot];option.channel=channel;option.heavy=h!=0;
                option.kind=projectile?AbilityKind::projectile:AbilityKind::melee;
                option.range_m=weapon_system_.range(b.gear);option.stamina_cost=d->stamina_cost;
                option.windup_s=d->windup_s;option.duration_s=d->windup_s+d->active_s+d->recovery_s;
                option.hold_s=projectile?projectile_draw(b.gear):h?std::min(config_.attack_charge_max_s,config_.attack_hold_threshold_s+.04):std::min(.1,config_.attack_hold_threshold_s*.5);
                // 同一武器若兼有投射重击，轻击不得因满蓄力自动落入重击阈值。
                const bool has_heavy=ability_system_.resolve(actor.kind,weapon_system_.moveset_index(b.gear),true).attack!=nullptr;
                if(projectile&&has_heavy&&!h)option.hold_s=std::min(option.hold_s,std::max(0.,config_.attack_hold_threshold_s-.04));
                const bool hold_reachable=!projectile||!h||option.hold_s+1e-9>=config_.attack_hold_threshold_s;
                option.damage_scale=d->damage_scale;
                option.admissible=hold_reachable&&attack_rule(*d).permits(tags)&&attack_rule(*light,true).permits(tags)&&result.stamina+1e-6>=option.stamina_cost;
                result.max_range_m=std::max(result.max_range_m,option.range_m);
            }
        }else if(b.kind==BindingKind::guard){
            const auto& g=*weapon_system_.profile(b.gear).guard;
            auto& option=result.guards[i];option.gear=b.gear;option.flag=input_flag(channel);
            option.stamina_cost=g.stamina;option.half_angle_deg=g.half_angle_deg;
            option.admissible=action_policies_.guard.permits(tags)&&result.stamina+1e-6>=g.stamina;
        }
    }
    return result;
}
bool ActionSystem::advance_innate(ActorRuntime& a,double dt){
    if(execution(a).kind!=AbilityKind::contact_charge)return false;
    if(status_rules_.hit_stun_pauses&&a.status.hit_stun>1e-9)return true;
    a.advance_mode(dt); // 自身能力也只由动作域推进时钟
    if(a.mode==NAUTILUS_RECOVER||a.mode==NAUTILUS_STUNNED){
        if(!a.mode_remaining())a.set_mode(NAUTILUS_CHASE);
        return true;
    }
    const auto* ability=ability_system_.resolve(a.kind,0,false).innate;
    if(!ability||!can_attack(a.id,a.target_id)){a.set_mode(NAUTILUS_IDLE);return true;}
    if(a.mode==NAUTILUS_WINDUP&&!a.mode_remaining())a.set_mode(NAUTILUS_CHARGE,ability->active_s);
    return true;
}
void ActionSystem::finish_contact(ActorRuntime& a,bool obstructed){
    if(a.mode!=NAUTILUS_CHARGE)return;
    if(obstructed){interrupt_innate(a,2.);return;}
    if(const auto* ability=ability_system_.resolve(a.kind,0,false).innate)a.set_mode(NAUTILUS_RECOVER,ability->recovery_s);
}
void ActionSystem::interrupt_innate(ActorRuntime& a,double duration){
    if(execution(a).kind==AbilityKind::contact_charge)a.set_mode(NAUTILUS_STUNNED,duration);
}
void ActionSystem::stop_sustained(ActorRuntime& a)noexcept{
    if(a.combat)a.combat->sustained.clear();
    if(a.stance_==NAUTILUS_GUARD)a.stance_=NAUTILUS_WALK;
}
AbilityKind ActionSystem::update_sustained(ActorRuntime& a,double dt){
    if(!a.combat||!a.control)return AbilityKind::none;
    ResolvedBinding selected{};AbilityKind kind=AbilityKind::none;
    if(!a.height_&&dodge_elapsed(a)<0&&switch_phase(a)<0&&a.mode!=NAUTILUS_REST){
        const auto guard=guard_binding(a,true);
        if(guard.gear&&attack_remaining(a)<=0&&action_policies_.guard.permits(actor_tags(a))){
            selected=guard;kind=AbilityKind::guard;
        }else if(!a.status.staggered()&&aim_requested(a)){
            for(auto channel:{InputChannel::primary,InputChannel::secondary}){
                const auto b=binding(a,channel);
                if(b.kind==BindingKind::aim&&b.gear==movement_attack_gear(a)&&
                    (a.control->flags_&(input_flag(channel)|NAUTILUS_INPUT_BOW_AIM))){selected=b;kind=AbilityKind::aim;break;}
            }
        }
    }
    const auto item=selected.gear?inventory_system_.worn_item_for(a.id,selected.slot):0;
    auto& held=a.combat->sustained;
    if(!item){stop_sustained(a);return AbilityKind::none;}
    if(held.kind!=kind||held.item!=item)held={kind,selected.gear,item,0.,false};
    else held.age_s+=dt;
    return kind;
}
bool ActionSystem::guard_active(const ActorRuntime& a)const noexcept{
    if(!a.combat||a.stance_!=NAUTILUS_GUARD||switch_phase(a)>=0)return false;
    const auto& held=a.combat->sustained;
    return held.kind==AbilityKind::guard&&held.item&&held.item==guard_item(a)&&held.gear==guard_gear(a);
}
bool ActionSystem::perfect_guard(const ActorRuntime& a)const noexcept{
    return guard_active(a)&&!a.combat->sustained.perfect_used&&a.combat->sustained.age_s<=config_.perfect_guard_s+1e-9;
}
void ActionSystem::consume_guard(ActorRuntime& a,bool perfect,double impact_scale){
    if(!guard_active(a))return;
    const auto& profile=*weapon_system_.profile(a.combat->sustained.gear).guard;
    if(!spend_stamina(a,perfect?profile.perfect_stamina:profile.stamina))return;
    if(perfect){
        a.combat->sustained.perfect_used=true;a.status.guard_stun=0;
        a.combat->counter_left_=config_.perfect_counter_window_s;
    }else{
        apply_guard_stun(a,config_.guard_stun_s*impact_scale);
        a.combat->counter_left_=config_.counter_window_s;
    }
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
    state.player_action=player_action_mode(actor);state.counter_left_s=actor.combat->counter_left_;
    state.guard_age_s=actor.combat->sustained.kind==AbilityKind::guard?actor.combat->sustained.age_s:0.;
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
        clear_attack_input(actor);stop_sustained(actor);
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
    player_state().flags_=0;stop_sustained(player_actor());player_state().jump_charge_s_=0;
    player_state().air_jump_press_=false;
    if(player_actor().stance_==NAUTILUS_DODGE||player_actor().stance_==NAUTILUS_STEP_DODGE||player_actor().stance_==NAUTILUS_GUARD)player_actor().stance_=NAUTILUS_WALK;
}
}
