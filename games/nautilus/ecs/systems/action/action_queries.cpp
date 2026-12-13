#include "nautilus/ecs/systems/action/action_queries.hpp"
#include "nautilus/rules/action_motion.hpp"
#include <algorithm>

namespace nautilus {
std::array<AttackSource,2> ActionQueries::sources(const std::array<ResolvedBinding,2>& bindings,
    const std::array<uint64_t,2>& items)const noexcept{
    std::array<AttackSource,2> result{};
    for(size_t i=0;i<bindings.size();++i){
        const auto& b=bindings[i];
        if(b.kind==BindingKind::attack&&b.gear)
            result[i]={ctx_.weapon_system_.moveset_index(b.gear),attack_source(b.gear,items[b.slot])};
    }
    return result;
}

ActorAbilities& ActionQueries::bound(const ActorRuntime& actor,const std::array<AttackSource,2>& attacks)const{
    if(!actor.action.abilities||actor.action.abilities->innate_ability_id!=actor.profile.innate_ability_id||actor.action.abilities->attacks!=attacks)
        actor.action.abilities=std::make_unique<ActorAbilities>(ctx_.ability_system_.bind(actor.profile.innate_ability_id,attacks));
    return *actor.action.abilities;
}

gamekit::ability::AbilitySet& ActionQueries::abilities(ActorRuntime& actor)const{
    std::array<AttackSource,2> attacks{};
    if(actor.combat){
        const auto main=worn(actor,0),off=worn(actor,1);
        attacks=sources({binding_for(actor,main,off,InputChannel::primary),binding_for(actor,main,off,InputChannel::secondary)},
            {ctx_.access_.worn_item(actor.id,0),ctx_.access_.worn_item(actor.id,1)});
    }
    return bound(actor,attacks).set;
}

const AttackDefinition* ActionQueries::combo_successor(ActorRuntime& actor,InputChannel channel,uint32_t gear,uint64_t item)const{
    // 缓冲与按住输入共用连段规则，换通道或换来源后从入口重新开始。
    const auto& combat=*actor.combat;
    const auto* current=combat.attack_definition_;
    if(!current||combat.attack_channel_!=channel||combat.attack_item_!=item)return nullptr;
    const auto* next=ctx_.ability_system_.next(*current);
    return next&&abilities(actor).contains(next->id,attack_source(gear,item))?next:nullptr;
}

gamekit::action::Tags ActionQueries::actor_tags(const ActorRuntime& actor) const noexcept {
    const auto& state=actor.action.state;
    StateContext context;
    context.armed=preferred_attack_gear(actor)!=0;
    context.guard_capable=guard_gear(actor)!=0;
    // 标签表达当前全部可用能力，而不是偏好的主攻通道，保持 AI 预览与执行准入一致。
    context.projectile_capable=has_projectile(attack_gear(actor,InputChannel::primary))||has_projectile(attack_gear(actor,InputChannel::secondary));
    context.guard_input=guard_requested(actor);
    context.movement_restricted=actor.reaction.staggered();
    if(actor.combat&&state.body().active()){
        const auto& combat=*actor.combat;
        const auto& timeline=state.body();
        context.dodge_invulnerable=dodge_elapsed(actor)>=0&&timeline.elapsed()<dodge_invulnerability(actor);
        const auto* action=combat.attack_definition_;
        const bool aiming=aim_requested(actor);
        context.movement_restricted=actor.reaction.staggered()||
            (attack_remaining(actor)>0&&!actor.attack_motion.approaching()&&!aiming&&(!action||action->movement_scale<=0));
    }
    return state.view(actor,context).tags();
}

ActionQueries::PreparedAttack ActionQueries::release_attack(const ActorRuntime& actor,double hold) const {
    const auto* heavy=entry_attack(actor,actor.combat->attack_gear_,true);
    if(heavy_release(hold,ctx_.config_.attack_hold_threshold_s,heavy!=nullptr))return {heavy,1};
    return {actor.combat->attack_definition_,actor.combat->combo_step_};
}

ActionRule ActionQueries::attack_rule(const AttackDefinition& definition,bool preparing) const noexcept {
    auto rule=preparing?ctx_.action_policies_.charge:ctx_.action_policies_.attack;
    // 蓄力不提前获得正式攻击授予的无敌或霸体。
    if(!preparing)rule.granted_tags|=definition.granted_tags;
    return rule;
}

double ActionQueries::attack_range(const ActorRuntime& actor)const noexcept {
    return ctx_.weapon_system_.range(actor.combat?actor.combat->attack_gear_:0);
}

std::optional<size_t> ActionQueries::melee_target_index(const ActorRuntime& actor)const noexcept {
    if(!actor.combat||!actor.combat->melee_target_)return {};
    return ctx_.actors_.index_of(*actor.combat->melee_target_);
}

ResolvedBinding ActionQueries::guard_binding(const ActorRuntime& actor,bool requested_only)const noexcept {
    ResolvedBinding available{};
    for(auto channel:{InputChannel::primary,InputChannel::secondary}){
        const auto b=binding(actor,channel);
        if(b.kind!=BindingKind::guard)continue;
        if(actor.control&&(actor.control->flags_&input_flag(channel)))return b;
        if(!available.gear)available=b;
    }
    return requested_only?ResolvedBinding{}:available;
}

bool ActionQueries::aim_requested(const ActorRuntime& actor)const noexcept {
    if(!actor.control||guard_requested(actor))return false;
    for(auto channel:{InputChannel::primary,InputChannel::secondary}){
        const auto b=binding(actor,channel);
        if(b.kind==BindingKind::aim&&(actor.control->flags_&aim_input(channel))&&
            b.gear==movement_attack_gear(actor))return true;
    }
    return false;
}

const AttackDefinition* ActionQueries::entry_attack(const ActorRuntime& actor,bool heavy,InputChannel channel)const noexcept {
    return ctx_.ability_system_.resolve(actor.profile.innate_ability_id,ctx_.weapon_system_.moveset_index(attack_gear(actor,channel)),heavy).attack;
}

std::optional<bool> ActionQueries::attack_permission(ActorId source,ActorId target)const {
    if(!target||source==target)return false;
    const auto* from=ctx_.actors_.find(source);
    const auto* to=ctx_.actors_.find(target);
    if(!from||from->behavior.mode==NAUTILUS_REST||(to&&to->behavior.mode==NAUTILUS_REST))return false;
    if(to&&ctx_.opponents_.contains({source,target})){
        const auto a=ctx_.access_.facts(source),b=ctx_.access_.facts(target);
        return a&&b&&a->alive&&b->alive;
    }
    // 玩家角色按驻留身份判定。临时操控 NPC 不会改变该 NPC 的阵营关系。
    if(to&&from->character&&to->character)return false;
    const auto known=ctx_.access_.attackable(source,target);
    if(!known)return std::nullopt;
    return *known&&to!=nullptr;
}

ActionRequestResult ActionQueries::target_admission(ActorId source,ActorId target)const{
    if(!target||target==UINT64_MAX)return true;
    const auto allowed=attack_permission(source,target);
    return allowed?ActionRequestResult(*allowed):ActionRequestResult(ActionRequestStatus::awaiting_authority);
}

AbilityExecution ActionQueries::execution(const ActorRuntime& actor)const noexcept {
    if(!actor.id||actor.behavior.mode==NAUTILUS_REST)return {};
    if(ctx_.ability_system_.resolve(actor.profile.innate_ability_id,0,false).innate){
        const auto target=actor.action.innate_target;
        switch(actor.action.state.body().id()){
            case innate_windup_action:return {AbilityKind::contact_charge,AbilityPhase::windup,0,0,target};
            case innate_contact_action:return {AbilityKind::contact_charge,AbilityPhase::active,0,0,target};
            case innate_recovery_action:return {AbilityKind::contact_charge,AbilityPhase::recovery,0,0,target};
            case innate_interrupted_action:return {AbilityKind::contact_charge,AbilityPhase::interrupted,0,0,target};
            default:break;
        }
    }
    if(!actor.combat)return {};
    const auto& c=*actor.combat;const auto& timeline=actor.action.state.body();
    if(timeline.id()==NAUTILUS_ATTACK_PRESS||timeline.id()==NAUTILUS_PRIMARY_ACTION){
        const auto kind=has_projectile(c.attack_gear_)?AbilityKind::projectile:c.gather_target_?AbilityKind::gather:AbilityKind::melee;
        const auto phase=actor.attack_motion.approaching()?AbilityPhase::approach:timeline.id()==NAUTILUS_ATTACK_PRESS?AbilityPhase::prepare:
            timeline.elapsed()<c.attack_windup_-1e-9?AbilityPhase::windup:
            timeline.elapsed()<c.attack_windup_+c.attack_active_-1e-9?AbilityPhase::active:AbilityPhase::recovery;
        const ActorId target=kind==AbilityKind::projectile?c.projectile_target_:c.melee_target_.value_or(0);
        return {kind,phase,c.attack_gear_,c.attack_item_,target};
    }
    const auto& held=c.sustained;
    if(held.kind!=AbilityKind::none)return {held.kind,AbilityPhase::sustained,held.gear,held.item,held.kind==AbilityKind::aim?actor.ai.target_id:0};
    return {};
}

double ActionQueries::threat_range(const ActorRuntime& actor)const noexcept {
    const auto active=execution(actor);
    if(active.kind==AbilityKind::contact_charge){
        const auto* ability=ctx_.ability_system_.resolve(actor.profile.innate_ability_id,0,false).innate;
        return ability?std::max(actor.profile.behavior.charge_start_m,ability->contact_range_m+ctx_.config_.charge_speed*ability->active_s):0.;
    }
    if(active.kind==AbilityKind::melee||active.kind==AbilityKind::projectile)return ctx_.weapon_system_.range(active.gear);
    return 0.;
}

AbilityOptions ActionQueries::ability_options(const ActorRuntime& actor,uint64_t preview_item)const {
    AbilityOptions result;
    const auto stats=ctx_.access_.facts(actor.id);
    if(!stats||!stats->alive||actor.behavior.mode==NAUTILUS_REST)return result;
    result.stamina=stats->stamina;result.execution=execution(actor);result.threat_range_m=threat_range(actor);
    result.busy=actor.action.state.body().active()||actor.action.state.equipment().active()||actor.action.pending_item;
    if(actor.combat){
        const auto& c=*actor.combat;
        result.holding=c.attack_input_held_;result.awaiting_commit=c.attack_release_pending_;
        result.held_channel=c.attack_input_channel_;result.held_item=c.attack_input_item_;
        result.held_target=c.preparation_target();result.held_s=preparation_hold(actor);
        result.held_range_m=ctx_.weapon_system_.range(c.attack_gear_);
    }
    auto tags=actor_tags(actor);
    // 预测下一条意图时，旧 AI 防御输入可释放；不删除硬直、空中等客观标签。
    tags&=~action_tags::guard_input;
    result.can_switch=!result.busy&&!result.holding&&!buffered_dodge(actor)&&ctx_.action_policies_.weapon_switch.permits(tags);
    result.evade_cost=ctx_.config_.step_dodge_stamina;
    result.can_evade=ctx_.action_policies_.evade.permits(tags)&&stats->can_spend_stamina(result.evade_cost);
    result.can_cancel_guard=can_cancel_attack(actor,NAUTILUS_CANCEL_GUARD)&&!buffered_dodge(actor);
    result.can_cancel_evade=can_cancel_attack(actor,NAUTILUS_CANCEL_DODGE)&&!buffered_dodge(actor);
    std::array<uint32_t,2> gear{worn(actor,0),worn(actor,1)};
    std::array<uint64_t,2> items{ctx_.access_.worn_item(actor.id,0),ctx_.access_.worn_item(actor.id,1)};
    if(preview_item){
        const auto next=ctx_.access_.item_gear(actor.id,preview_item);
        if(!next)return {};
        const auto slot=static_cast<size_t>(ctx_.access_.gear_slot(next-1));
        if(slot>=gear.size()||items[slot]==preview_item)return {};
        gear[slot]=next;items[slot]=preview_item;
    }
    // 能力标签按预览穿戴重新推导，其他准入标签保持真实。
    tags&=~(action_tags::armed|action_tags::guard_capable|action_tags::projectile_capable);
    std::array<ResolvedBinding,2> bindings{binding_for(actor,gear[0],gear[1],InputChannel::primary),
        binding_for(actor,gear[0],gear[1],InputChannel::secondary)};
    // 换装预览只构建局部授予关系，不覆盖实际能力。
    const auto grants=sources(bindings,items);
    std::optional<ActorAbilities> preview;
    if(preview_item)preview.emplace(ctx_.ability_system_.bind(actor.profile.innate_ability_id,grants));
    const auto& abilities=preview?preview->set:bound(actor,grants).set;
    const auto stamina=stats->stamina_budget();
    for(const auto& b:bindings){
        if(b.kind==BindingKind::attack){tags|=action_tags::armed;if(has_projectile(b.gear))tags|=action_tags::projectile_capable;}
        if(b.kind==BindingKind::guard)tags|=action_tags::guard_capable;
    }
    for(size_t i=0;i<bindings.size();++i){
        const auto b=bindings[i];const auto channel=static_cast<InputChannel>(i);
        if(!b.gear||(!items[b.slot]&&b.gear!=unarmed_gear))continue;
        if(b.kind==BindingKind::attack){
            const bool projectile=has_projectile(b.gear);
            const auto* light=ctx_.ability_system_.resolve(actor.profile.innate_ability_id,grants[i].moveset,false).attack;
            const auto* heavy=ctx_.ability_system_.resolve(actor.profile.innate_ability_id,grants[i].moveset,true).attack;
            if(!light||!grants[i].source)continue;
            const gamekit::ability::ActivationContext context{tags,std::span(&stamina,1),grants[i].source};
            const bool can_prepare=light->check_tags(tags)==gamekit::ability::Error::none&&attack_rule(*light,true).permits(tags);
            for(size_t h=0;h<2;++h){
                const auto* d=h?heavy:light;
                if(!d)continue;
                auto& option=result.attacks[2*i+h];
                option.gear=b.gear;option.item=items[b.slot];option.channel=channel;option.heavy=h!=0;
                option.kind=projectile?AbilityKind::projectile:AbilityKind::melee;
                option.range_m=ctx_.weapon_system_.range(b.gear);option.stamina_cost=d->cost("stamina");
                option.windup_s=d->windup_s;option.duration_s=d->windup_s+d->active_s+d->recovery_s;
                option.hold_s=projectile?projectile_draw(b.gear):h?std::min(ctx_.config_.attack_charge_max_s,ctx_.config_.attack_hold_threshold_s+.04):std::min(.1,ctx_.config_.attack_hold_threshold_s*.5);
                // 同一武器若兼有投射重击，轻击不得因满蓄力自动落入重击阈值。
                if(projectile&&heavy&&!h)option.hold_s=std::min(option.hold_s,std::max(0.,ctx_.config_.attack_hold_threshold_s-.04));
                const bool hold_reachable=!projectile||!h||option.hold_s+1e-9>=ctx_.config_.attack_hold_threshold_s;
                option.damage_scale=d->damage_scale;
                option.admissible=hold_reachable&&can_prepare&&attack_rule(*d).permits(tags)&&
                    abilities.can_activate(d->id,context)==gamekit::ability::Error::none;
                result.max_range_m=std::max(result.max_range_m,option.range_m);
            }
        }else if(b.kind==BindingKind::guard){
            const auto& g=*ctx_.weapon_system_.profile(b.gear).guard;
            auto& option=result.guards[i];option.gear=b.gear;option.flag=input_flag(channel);
            option.stamina_cost=g.stamina;option.half_angle_deg=g.half_angle_deg;
            option.admissible=ctx_.action_policies_.guard.permits(tags)&&stats->can_spend_stamina(g.stamina);
        }
    }
    return result;
}

bool ActionQueries::guard_active(const ActorRuntime& a)const noexcept {
    if(!a.combat||a.action.stance_!=NAUTILUS_GUARD||switch_phase(a)>=0)return false;
    const auto& held=a.combat->sustained;
    return held.kind==AbilityKind::guard&&(held.item||held.gear==unarmed_gear)&&held.item==guard_item(a)&&held.gear==guard_gear(a);
}

bool ActionQueries::perfect_guard(const ActorRuntime& a)const noexcept {
    return a.player_controlled()&&guard_active(a)&&guard_gear(a)!=unarmed_gear&&!a.combat->sustained.perfect_used&&a.combat->sustained.age_s<=ctx_.config_.perfect_guard_s+1e-9;
}

bool ActionQueries::any_attack_active()const noexcept {
    for(const auto& actor:ctx_.actors_)
        if(is_innate_action(actor.action.state.body().id())||(actor.combat&&attack_remaining(actor)>0))return true;
    return false;
}

nautilus_attack_state ActionQueries::attack_state(const ActorRuntime& actor) const noexcept {
    nautilus_attack_state state{};
    if(!actor.control||!actor.combat)return state;
    state.player_action=actor_action_mode(actor);state.counter_left_s=actor.combat->counter_left_;
    state.guard_age_s=actor.combat->sustained.kind==AbilityKind::guard?actor.combat->sustained.age_s:0.;
    state.jump_charge_phase=std::clamp(actor.jump_motion.jump_charge_s_/ctx_.config_.jump_hold_max_s,0.,1.);
    if(dodge_elapsed(actor)>=0)state.evade_direction=(*actor.control).dodge_direction_;
    state.buffered=buffered_attack(actor);state.dodge_buffered=buffered_dodge(actor);
    state.debug=(*actor.combat).attack_debug_;state.last_debug=(*actor.combat).last_attack_debug_;
    if(attack_remaining(actor)>0&&melee_target_index(actor))state.debug.target_distance_m=distance(actor.pose.p,ctx_.actors_[*melee_target_index(actor)].pose.p);
    if(attack_remaining(actor)>0)state.debug.attack_range_m=attack_range(actor);
    if(attack_remaining(actor)<=0||!(*actor.combat).attack_definition_)return state;
    state.serial=actor.action.state.body().serial();state.combo_step=(*actor.combat).combo_step_;
    if(preparing_attack(actor)){
        const auto* preview=release_attack(actor,preparation_hold(actor)).definition;
        state.stage=actor.attack_motion.approaching()?NAUTILUS_ATTACK_APPROACH:preparation_stage(preparation_hold(actor),ctx_.config_.attack_hold_threshold_s);
        state.gear=(*actor.combat).attack_gear_;state.heavy=preview->heavy;state.cancel_actions=attack_cancel_mask(actor);
        state.attack_charge_phase=std::clamp(preparation_hold(actor)/(has_projectile((*actor.combat).attack_gear_)?projectile_draw((*actor.combat).attack_gear_):ctx_.config_.attack_charge_max_s),0.,1.);
        state.attack_prepare_fraction=preparation_fraction(actor);
        std::copy(preview->id.begin(),preview->id.end(),state.action_id);
        const auto& attack=*ctx_.weapon_system_.profile(state.gear).attack;
        const auto& animation=attack.projectile?attack.projectile->prepare_animation:preview->animation;
        std::copy(animation.begin(),animation.end(),state.animation);
        return state;
    }
    std::copy((*actor.combat).attack_definition_->id.begin(),(*actor.combat).attack_definition_->id.end(),state.action_id);
    std::copy((*actor.combat).attack_definition_->animation.begin(),(*actor.combat).attack_definition_->animation.end(),state.animation);
    state.duration_s=actor.action.state.body().duration();state.windup_s=(*actor.combat).attack_windup_;
    state.active_s=(*actor.combat).attack_active_;state.gear=(*actor.combat).attack_gear_;state.heavy=(*actor.combat).attack_heavy_;state.counter=(*actor.combat).attack_counter_;
    state.elapsed_s=actor.action.state.body().elapsed();
    if(actor.attack_motion.approaching())state.stage=NAUTILUS_ATTACK_APPROACH;
    else state.stage=swing_stage(state.elapsed_s,state.windup_s,state.active_s);
    state.cancel_actions=attack_cancel_mask(actor);
    return state;
}

const AttackDefinition* ActionQueries::entry_attack(const ActorRuntime& actor,uint32_t gear,bool heavy) const noexcept {
    // 以实际穿戴的物品解析动作集；换装成功后下一次请求自然读取新能力。
    return ctx_.ability_system_.resolve(actor.profile.innate_ability_id,ctx_.weapon_system_.moveset_index(gear),heavy).attack;
}

double ActionQueries::attack_remaining(const ActorRuntime& actor)const noexcept {
    const auto& t=actor.action.state.body();
    if(t.id()==NAUTILUS_ATTACK_PRESS)return std::max(.02,t.remaining());
    return t.id()==NAUTILUS_PRIMARY_ACTION?t.remaining():0.;
}

double ActionQueries::dodge_elapsed(const ActorRuntime& actor) const noexcept {
    const auto& t=actor.action.state.body();
    return t.id()==NAUTILUS_DODGE_FORWARD||t.id()==NAUTILUS_STEP_EVADE?t.elapsed():-1.;
}

bool ActionQueries::buffered_attack(const ActorRuntime& actor) const noexcept {
    const auto* entry=actor.action.state.buffered_command();
    return entry&&is_attack_command(entry->payload.kind);
}

bool ActionQueries::buffered_dodge(const ActorRuntime& actor) const noexcept {
    const auto* entry=actor.action.state.buffered_command();
    return entry&&(entry->payload.kind==NAUTILUS_DODGE_FORWARD||entry->payload.kind==NAUTILUS_STEP_EVADE);
}

ActionQueries::CancelWindows ActionQueries::cancel_windows(const AttackDefinition& definition,double duration,double windup) const noexcept {
    const auto mask=definition.cancel_actions;
    return {{
        {definition.cancel_windup?mask&uint32_t(NAUTILUS_CANCEL_GUARD):0u,0.,windup},
        {mask&~uint32_t(NAUTILUS_CANCEL_DODGE),duration-definition.cancel_recovery_s,duration},
        {mask&uint32_t(NAUTILUS_CANCEL_DODGE),0.,duration*ctx_.config_.attack_dodge_cancel_phase}
    }};
}

uint32_t ActionQueries::attack_cancel_mask(const ActorRuntime& actor) const noexcept {
    if(preparing_attack(actor))return prepare_cancellations(actor.attack_motion.approaching());
    if(!actor.combat||!actor.combat->attack_definition_||attack_remaining(actor)<=0)return 0;
    const auto& t=actor.action.state.body();
    const auto& definition=*actor.combat->attack_definition_;
    const auto mask=definition.cancel_actions;
    const auto windows=cancel_windows(definition,t.duration(),actor.combat->attack_windup_);
    auto allowed=gamekit::action::cancel_mask(t.elapsed(),windows);
    if(actor.attack_motion.approaching())allowed|=NAUTILUS_CANCEL_MOVE|(mask&NAUTILUS_CANCEL_DODGE);
    return allowed;
}

bool ActionQueries::can_cancel_attack(const ActorRuntime& actor, uint32_t action) const noexcept {
    if(attack_remaining(actor)<=0)return true;
    // 业务判断与快照共用取消窗口，不在每步复制动作字符串。
    return (attack_cancel_mask(actor)&action)!=0;
}

bool ActionQueries::preparing_attack(const ActorRuntime& actor) const noexcept {return actor.action.state.body().id()==NAUTILUS_ATTACK_PRESS;}

double ActionQueries::preparation_fraction(const ActorRuntime& actor) const noexcept {
    if(!preparing_attack(actor))return 0;
    if(has_projectile((*actor.combat).attack_gear_))return std::clamp(preparation_hold(actor)/projectile_draw((*actor.combat).attack_gear_),0.,1.);
    return preparation_pose(actor.action.state.body().elapsed(),preparation_hold(actor),ctx_.config_.attack_prepare_min_s,ctx_.config_.attack_charge_max_s);
}

uint32_t ActionQueries::actor_action_mode(const ActorRuntime& actor) const noexcept {
    if(actor.reaction.staggered())return NAUTILUS_PLAYER_STAGGER;
    if(dodge_elapsed(actor)>=0)return NAUTILUS_PLAYER_DODGE;
    if(attack_remaining(actor)>0)return NAUTILUS_PLAYER_ATTACK;
    if(actor.detached())return NAUTILUS_PLAYER_AIRBORNE;
    if(actor.action.stance_==NAUTILUS_GUARD)return NAUTILUS_PLAYER_GUARD;
    return (*actor.control).walk_||(*actor.control).steer_?NAUTILUS_PLAYER_MOVE:NAUTILUS_PLAYER_IDLE;
}

double ActionQueries::dodge_duration(const ActorRuntime& actor) const noexcept {
    return actor.action.state.body().duration();
}

double ActionQueries::dodge_invulnerability(const ActorRuntime& actor) const noexcept {
    return actor.control->dodge_invulnerable_s_;
}

}
