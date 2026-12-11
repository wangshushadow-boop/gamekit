#include "nautilus/systems/action/ability_actions.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
namespace {
// 每个阶段复用角色的全身时间线；阶段编号仅由能力域解释。
bool start_innate_phase(ActorRuntime& a,uint32_t phase,double seconds,ActorId target){
    return a.start_action({phase,target,{},a.id},seconds,{},0);
}
void transition_innate(ActorRuntime& a,uint32_t phase,double seconds){
    a.state.body().timeline.cancel();
    require(start_innate_phase(a,phase,seconds,a.innate_target),"innate action transition");
}
void finish_innate(ActorRuntime& a){
    a.state.body().timeline.cancel();a.innate_target=0;
}
}
bool AbilityActions::start_innate(const AbilityRequest& request) {
    const auto source=ctx_.actors_.index_of(request.actor),target=ctx_.actors_.index_of(request.target);
    if(!source||!target||!queries_.can_attack(request.actor,request.target))return false;
    auto& a=ctx_.actors_[*source];const auto& b=ctx_.actors_[*target];
    const auto* ability=ctx_.ability_system_.resolve(a.kind,0,false).innate;
    if(!ability||ability->hit_type!=HitType::contact_charge||!(queries_.actor_tags(a)&action_tags::alive)||
       a.mode==NAUTILUS_REST)return false;
    // 能力由定义和动作组决定，输入组件和 AI 行为均不参与准入。
    auto& t=a.state.body().timeline;
    if(t.active()){
        if(!is_innate_action(t.id())||!a.status.staggered())return false;
        finish_innate(a);
    }
    if(!start_innate_phase(a,innate_windup_action,ctx_.config_.windup,b.id))return false;
    a.innate_target=b.id;
    if(ctx_.spatial_.distance(a.pose.p,b.pose.p)>.001)
        a.attack_motion.request(a.pose.f,ctx_.spatial_.direction(a.pose.p,b.pose.p),0.,true);
    ctx_.effects_.say(ctx_.effects_.user,NAUTILUS_BEAST_WINDUP);return true;
}
bool AbilityActions::advance_innate(ActorRuntime& a,double dt) {
    auto& t=a.state.body().timeline;
    if(!is_innate_action(t.id()))return false;
    if(ctx_.status_rules_.hit_stun_pauses&&a.status.hit_stun>1e-9)return true;
    const auto* ability=ctx_.ability_system_.resolve(a.kind,0,false).innate;
    if(!ability){finish_innate(a);return true;}
    const auto phase=t.id();
    if(phase!=innate_recovery_action&&phase!=innate_interrupted_action&&!queries_.can_attack(a.id,a.innate_target)){
        finish_innate(a);return true;
    }
    t.advance(dt);
    if(!t.complete())return true;
    if(phase==innate_windup_action)transition_innate(a,innate_contact_action,ability->active_s);
    else if(phase!=innate_contact_action)finish_innate(a);
    // 有效段末步的碰撞与提交先完成，随后才收招。
    return true;
}
void AbilityActions::finish_contact(ActorRuntime& a,bool obstructed) {
    if(a.state.body().timeline.id()!=innate_contact_action)return;
    if(obstructed){interrupt_innate(a,2.);return;}
    if(const auto* ability=ctx_.ability_system_.resolve(a.kind,0,false).innate)
        transition_innate(a,innate_recovery_action,ability->recovery_s);
}
void AbilityActions::interrupt_innate(ActorRuntime& a,double duration) {
    if(is_innate_action(a.state.body().timeline.id()))transition_innate(a,innate_interrupted_action,duration);
}

void AbilityActions::select_target(ActorRuntime& owner,ActorId locked_id){
    const auto& config=ctx_.config_;const auto& weapons=ctx_.weapon_system_;const auto& abilities=ctx_.ability_system_;
    const auto& world=ctx_.world_;const auto& space=ctx_.spatial_;const auto range=queries_.attack_range(owner);
    if(!owner.combat||locked_id==UINT64_MAX||!world.target||!world.frame)return;
    const auto frame=world.frame(world.user,owner);
    auto& combat=*owner.combat;
    const auto& pose=owner.pose;
    const auto& attack=weapons.profile(combat.attack_gear_).attack;
    if(!attack)return;
    const double stop=attack->approach_distance_m;
    if(owner.player_controlled()&&!locked_id&&weapons.gathers(combat.attack_gear_,abilities))
        combat.gather_target_=nearest_gather_resource(owner,config,world,std::nullopt,true,space);
    const auto ids=locked_id?std::vector<ActorId>{locked_id}:world.nearby?world.nearby(world.user,owner.pose.p,std::max(range,config.melee_assist_range_m)):std::vector<ActorId>{};
    bool rear=false;
    double best_distance=std::numeric_limits<double>::infinity(),best_angle=best_distance;
    for(const auto id:ids){
        if(id==owner.id)continue;
        const auto fact=world.target(world.user,owner,id);
        if(!fact||!fact->attackable)continue;
        const auto& target=*fact;
        const auto relation=space.relative(pose,frame,target.position,target.frame);
        const double d=relation.path_m,separation=relation.range_m;
        if(separation>std::max(range,config.melee_assist_range_m))continue;
        ++combat.attack_debug_.near_targets;
        if(!target.visible){++combat.attack_debug_.selection_occluded;continue;}
        const auto direction=relation.direction;
        const double angle=angular(pose.f,direction)*180/std::numbers::pi;
        const bool behind=owner.player_controlled()&&!locked_id&&separation<=range&&angle>90.;
        if(!behind&&(rear||combat.gather_target_))continue;
        if(!behind&&owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS&&!locked_id&&angle>config.attack_assist_angle_deg){
            ++combat.attack_debug_.selection_angle;continue;
        }
        if(behind==rear&&(separation>best_distance||(separation==best_distance&&
            (angle>best_angle||(angle==best_angle&&target.id>=combat.melee_target_.value_or(UINT64_MAX))))))continue;
        rear=behind;best_distance=separation;best_angle=angle;
        combat.melee_target_=target.id;
        combat.attack_debug_.target_id=target.id;combat.attack_debug_.target_distance_m=d;
        owner.attack_motion.request(pose.f,direction,!owner.airborne()&&(!owner.control||!owner.control->walk_)&&separation>stop?
            std::max(0.,space.approach_gap(relation,stop)+.01):0.,behind);
    }
    if(rear)combat.gather_target_.reset();
}

void AbilityActions::stop_sustained(ActorRuntime& a)noexcept {
    if(a.combat)a.combat->sustained.clear();
    if(a.stance_==NAUTILUS_GUARD)a.stance_=NAUTILUS_WALK;
}

CommandGate AbilityActions::guard_interrupt_gate(const ActorRuntime& actor) const {
    const bool attack=queries_.attack_remaining(actor)>0;
    if(attack&&queries_.buffered_dodge(actor))return {};
    return actor.state.arbitration_gate(ctx_.action_policies_.guard,attack,queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_GUARD),false,
        action_tags::attacking,NAUTILUS_CANCEL_GUARD);
}

CommandGate AbilityActions::sustained_gate(const ActorRuntime& actor,const ResolvedBinding& binding,bool before_actions) const {
    if(!actor.control||!actor.combat||!binding.gear||actor.mode==NAUTILUS_REST)return {};
    CommandGate gate{{},Admission::start};
    if(binding.kind==BindingKind::guard){
        if(!before_actions&&queries_.attack_remaining(actor)>0)return {};
        gate=guard_interrupt_gate(actor);
    }else if(binding.kind==BindingKind::aim&&binding.gear==queries_.movement_attack_gear(actor)){
        gate.policy.blocked_tags=action_tags::staggered|action_tags::guard_input;
    }else return {};
    gate.policy.required_tags|=action_tags::grounded;
    gate.policy.blocked_tags|=action_tags::evading|action_tags::switching;
    return gate;
}

AbilityKind AbilityActions::update_sustained(ActorRuntime& a,double dt) {
    if(!a.combat||!a.control)return AbilityKind::none;
    ResolvedBinding selected{};AbilityKind kind=AbilityKind::none;
    {
        const auto tags=queries_.actor_tags(a);
        const auto guard=queries_.guard_binding(a,true);
        if(guard.gear&&sustained_gate(a,guard).decide(tags)==Admission::start){
            selected=guard;kind=AbilityKind::guard;
        }else if(queries_.aim_requested(a)){
            for(auto channel:{InputChannel::primary,InputChannel::secondary}){
                const auto b=queries_.binding(a,channel);
                if(b.kind==BindingKind::aim&&sustained_gate(a,b).decide(tags)==Admission::start&&
                    (a.control->flags_&aim_input(channel))){selected=b;kind=AbilityKind::aim;break;}
            }
        }
    }
    const auto item=selected.gear?ctx_.access_.worn_item(a.id,selected.slot):0;
    auto& held=a.combat->sustained;
    if(!item&&selected.gear!=unarmed_gear){stop_sustained(a);return AbilityKind::none;}
    if(held.kind!=kind||held.item!=item)held={kind,selected.gear,item,0.,false};
    else held.age_s+=dt;
    return kind;
}

void AbilityActions::clear_definition_references()noexcept {
    for(auto& actor:ctx_.actors_)if(actor.combat)actor.combat->attack_definition_=nullptr;
}

void AbilityActions::clear_attack_buffer(ActorRuntime& actor) noexcept {
    if(queries_.buffered_attack(actor))actor.state.body().buffer.clear();
}

void AbilityActions::begin_combat_debug(ActorRuntime& actor) noexcept {
    const auto serial=(*actor.combat).attack_debug_.serial+1;
    (*actor.combat).attack_debug_={};(*actor.combat).attack_debug_.serial=serial;(*actor.combat).attack_debug_.status=NAUTILUS_DEBUG_RUNNING;
    (*actor.combat).attack_debug_.attack_range_m=queries_.attack_range(actor);
}

void AbilityActions::cancel_attack(ActorRuntime& actor) noexcept {
    if(!actor.combat)return;
    (*actor.combat).aim_ray_.reset();
    if((*actor.combat).attack_debug_.status==NAUTILUS_DEBUG_RUNNING){
        (*actor.combat).attack_debug_.status=NAUTILUS_DEBUG_CANCELLED;
        if(queries_.melee_target_index(actor))(*actor.combat).attack_debug_.target_distance_m=queries_.distance(actor.pose.p,ctx_.actors_[*queries_.melee_target_index(actor)].pose.p);
        (*actor.combat).last_attack_debug_=(*actor.combat).attack_debug_;
    }
    if(actor.state.body().timeline.id()==NAUTILUS_PRIMARY_ACTION||queries_.preparing_attack(actor))actor.state.body().timeline.cancel();
    clear_attack_input(actor);
    (*actor.combat).action_direction_={};actor.attack_motion.cancel();(*actor.combat).melee_target_.reset();(*actor.combat).gather_target_.reset();
    (*actor.combat).attack_definition_=nullptr;(*actor.combat).attack_gear_=0;(*actor.combat).attack_item_=0;(*actor.combat).projectile_target_=0;clear_attack_buffer(actor);(*actor.combat).combo_step_=0;
    (*actor.combat).effect_started_=(*actor.combat).attack_heavy_=(*actor.combat).attack_counter_=false;
    actor.combat->projectile_charge_=1.;
}

CommandGate AbilityActions::weapon_gate(const ActorRuntime& actor,const AttackDefinition& definition,InputChannel channel,bool prepared,const StateController& state) const {
    const auto gear=queries_.attack_gear(actor,channel);
    const auto item=queries_.attack_item(actor,channel);
    if(!gear||(!item&&gear!=unarmed_gear)||(prepared&&actor.combat->attack_item_!=item)||
       !queries_.owns_action(gear,definition))return {};
    auto gate=state.start_gate(NAUTILUS_PRIMARY_ACTION,definition.windup_s+definition.active_s+definition.recovery_s,queries_.attack_rule(definition));
    return ctx_.stamina_gate(gate,actor,definition.stamina_cost);
}

bool AbilityActions::start_weapon_attack(ActorRuntime& actor,const AttackDefinition& definition,ActorId locked_id,uint32_t combo_step,bool prepared,double prefix,InputChannel channel) {
    if(!actor.combat||!actor.id||(locked_id&&locked_id!=UINT64_MAX&&!queries_.can_attack(actor.id,locked_id)))return false;
    auto& combat=*actor.combat;
    const double duration=definition.windup_s+definition.active_s+definition.recovery_s;
    const auto tags=queries_.actor_tags(actor);
    const auto gear=queries_.attack_gear(actor,channel);const auto item=queries_.attack_item(actor,channel);
    if(weapon_gate(actor,definition,channel,prepared,actor.state).decide(tags)!=Admission::start)return false;
    if(!ctx_.spend_stamina(actor,definition.stamina_cost))return false;
    require(actor.start_action({NAUTILUS_PRIMARY_ACTION,locked_id,{},actor.id},duration,queries_.attack_rule(definition),tags),"start attack timeline");
    if(!prepared){combat.action_direction_={};actor.attack_motion.cancel();combat.melee_target_.reset();combat.gather_target_.reset();}
    combat.attack_definition_=&definition;combat.combo_step_=combo_step;
    combat.attack_gear_=gear;combat.attack_item_=item;combat.attack_channel_=channel;combat.projectile_target_=queries_.has_projectile(combat.attack_gear_)?locked_id:0;
    combat.projectile_charge_=1.;
    combat.effect_started_=false;combat.attack_heavy_=definition.heavy;
    combat.attack_windup_=definition.windup_s;combat.attack_active_=definition.active_s;combat.attack_recovery_=definition.active_s+definition.recovery_s;
    combat.attack_damage_scale_=definition.damage_scale;combat.attack_impact_scale_=definition.impact_scale;
    combat.attack_counter_=combat.counter_left_>0&&!queries_.has_projectile(combat.attack_gear_);
    if(combat.attack_counter_){combat.attack_damage_scale_*=ctx_.config_.counter_damage_scale;combat.counter_left_=0;}
    if(!prepared){
        const auto serial=combat.attack_debug_.serial+1;
        combat.attack_debug_={};combat.attack_debug_.serial=serial;combat.attack_debug_.status=NAUTILUS_DEBUG_RUNNING;
        combat.attack_debug_.attack_range_m=queries_.attack_range(actor);
    }
    if(!prepared&&!queries_.has_projectile(combat.attack_gear_))
        select_target(actor,locked_id);
    if(prepared){
        // 从已展示的准备进度继续，绝不从动画起点重新播放前摇。
        actor.state.body().timeline.advance(release_elapsed(false,definition.windup_s,prefix));
        if(definition.heavy)combat.attack_damage_scale_*=std::lerp(1.,std::max(1.,ctx_.config_.attack_charge_damage_max/definition.damage_scale),
            std::clamp(((combat.attack_release_pending_?combat.attack_released_hold_s_:combat.attack_hold_s_)-ctx_.config_.attack_hold_threshold_s)/(ctx_.config_.attack_charge_max_s-ctx_.config_.attack_hold_threshold_s),0.,1.));
    }
    if(queries_.has_projectile(combat.attack_gear_)&&prepared){
        combat.projectile_charge_=std::clamp((combat.attack_release_pending_?combat.attack_released_hold_s_:combat.attack_hold_s_)/queries_.projectile_draw(combat.attack_gear_),0.,1.);
        actor.state.body().timeline.advance(std::max(0.,release_elapsed(true,definition.windup_s,prefix)-actor.state.body().timeline.elapsed()));
    }
    if(actor.player_controlled())ctx_.effects_.say(ctx_.effects_.user,NAUTILUS_SWING);
    return true;
}

void AbilityActions::consume_buffered_attack(ActorRuntime& actor) {
    if(!actor.combat)return;
    auto& combat=*actor.combat;
    if(!queries_.buffered_attack(actor)||actor.state.body().timeline.active())return;
    const auto queued=actor.state.body().buffer.peek()->payload;
    // 未知目标保留完整请求并明确反馈等待；已知失效消费缓存并拒绝，不能退化为无目标挥击。
    const auto allowed=queries_.target_admission(actor.id,queued.locked_id);
    if(!allowed){
        if(allowed.status!=ActionRequestStatus::awaiting_authority)actor.state.body().buffer.take();
        report_action(actor,queued,allowed,NAUTILUS_ACTION_COMMIT);return;
    }
    const auto next=*actor.state.body().buffer.take();
    if(next.actor_id!=actor.id)return;
    const auto channel=attack_channel(next.kind);const bool heavy=is_heavy_command(next.kind);
    const auto item=queries_.attack_item(actor,channel);
    if((!item&&queries_.attack_gear(actor,channel)!=unarmed_gear)||item!=next.source_item){report_action(actor,next,false,NAUTILUS_ACTION_COMMIT);return;}
    // 连段只能继承同一通道、同一装备实例的动作定义。
    const auto* definition=!heavy&&combat.attack_channel_==channel&&combat.attack_item_==item&&combat.attack_definition_&&!combat.attack_definition_->next_action.empty()
        ?queries_.next_attack(*combat.attack_definition_):nullptr;
    const uint32_t next_step=definition?combat.combo_step_+1:1;
    if(!definition)definition=queries_.entry_attack(actor,heavy,channel);
    report_action(actor,next,definition&&start_weapon_attack(actor,*definition,next.locked_id,next_step,false,0.,channel),NAUTILUS_ACTION_COMMIT);
}

void AbilityActions::clear_attack_input(ActorRuntime& actor) noexcept {
    (*actor.combat).attack_input_held_=(*actor.combat).attack_release_pending_=false;(*actor.combat).attack_hold_s_=(*actor.combat).attack_released_hold_s_=0;(*actor.combat).attack_press_target_=0;(*actor.combat).attack_input_item_=0;
}

bool AbilityActions::can_begin_prepare(const ActorRuntime& actor,const AttackDefinition& definition) const {
    return !queries_.buffered_dodge(actor)&&actor.state.can_start(NAUTILUS_ATTACK_PRESS,ctx_.config_.attack_charge_max_s,queries_.attack_rule(definition,true),queries_.actor_tags(actor));
}

bool AbilityActions::begin_attack_prepare(ActorRuntime& actor, uint64_t locked_id,bool chain) {
    auto& combat=*actor.combat;
    const auto channel=combat.attack_input_held_?combat.attack_input_channel_:InputChannel::primary;
    const auto gear=queries_.attack_gear(actor,channel);const auto item=queries_.attack_item(actor,channel);
    if(!gear||(!item&&gear!=unarmed_gear)||(combat.attack_input_held_&&item!=combat.attack_input_item_))return false;
    const auto* definition=queries_.entry_attack(actor,false,channel);
    uint32_t combo=1;
    if(chain&&combat.attack_channel_==channel&&combat.attack_item_==item&&(*actor.combat).attack_definition_&&queries_.owns_action(gear,*(*actor.combat).attack_definition_)&&!(*actor.combat).attack_definition_->next_action.empty()){
        if(const auto* next=queries_.next_attack(*(*actor.combat).attack_definition_)){definition=next;combo=(*actor.combat).combo_step_+1;}
    }
    if(!definition||!can_begin_prepare(actor,*definition))return false;
    if(!actor.start_action({NAUTILUS_ATTACK_PRESS,locked_id,{},actor.id},ctx_.config_.attack_charge_max_s,queries_.attack_rule(*definition,true),queries_.actor_tags(actor)))return false;
    (*actor.combat).action_direction_={};actor.attack_motion.cancel();(*actor.combat).melee_target_.reset();(*actor.combat).gather_target_.reset();
    (*actor.combat).attack_definition_=definition;combat.attack_gear_=gear;combat.attack_item_=item;combat.attack_channel_=channel;combat.combo_step_=combo;
    combat.projectile_target_=queries_.has_projectile(gear)?locked_id:0;
    (*actor.combat).attack_heavy_=(*actor.combat).attack_counter_=(*actor.combat).effect_started_=false;
    combat.projectile_charge_=1.;
    begin_combat_debug(actor);
    if(!queries_.has_projectile((*actor.combat).attack_gear_))
        select_target(actor,locked_id);
    return true;
}

CommandGate AbilityActions::press_gate(const ActorRuntime& actor,InputChannel channel) const {
    const auto gear=queries_.attack_gear(actor,channel);const auto item=queries_.attack_item(actor,channel);
    if(!gear||(!item&&gear!=unarmed_gear)||(queries_.has_projectile(gear)&&actor.state.body().timeline.active()))return {};
    if(queries_.preparing_attack(actor)&&actor.combat->attack_channel_!=channel)return {};
    const auto* definition=queries_.entry_attack(actor,false,channel);
    if(!definition||queries_.switching(actor)||actor.combat->attack_input_held_||queries_.buffered_dodge(actor))return {};
    const auto rule=queries_.attack_rule(*definition,true);
    if(actor.state.body().timeline.active())return {rule,Admission::buffer};
    return actor.state.start_gate(NAUTILUS_ATTACK_PRESS,ctx_.config_.attack_charge_max_s,rule);
}

ActionRequestResult AbilityActions::attack_press(ActorRuntime& actor, uint64_t locked_id,InputChannel channel) {
    if(const auto admission=queries_.target_admission(actor.id,locked_id);!admission)return admission;
    const auto admission=press_gate(actor,channel).decide(queries_.actor_tags(actor));
    if(admission==Admission::reject)return false;
    (*actor.combat).attack_input_held_=true;(*actor.combat).attack_input_channel_=channel;(*actor.combat).attack_input_item_=queries_.attack_item(actor,channel);(*actor.combat).attack_hold_s_=0;(*actor.combat).attack_press_target_=locked_id;
    // 已提交的挥击不能被下一次按下打断；释放时进入原有单槽连击缓冲。
    if(admission==Admission::start&&!begin_attack_prepare(actor,locked_id)){clear_attack_input(actor);return false;}
    return true;
}

bool AbilityActions::can_release_prepare(const ActorRuntime& actor,InputChannel channel) const {
    return queries_.preparing_attack(actor)&&!actor.combat->attack_release_pending_&&actor.combat->attack_input_channel_==channel;
}


ActionRequestResult AbilityActions::attack_release(ActorRuntime& actor,InputChannel channel) {
    if(!(*actor.combat).attack_input_held_||(*actor.combat).attack_input_channel_!=channel)return false;
    if(queries_.attack_item(actor,channel)!=actor.combat->attack_input_item_){cancel_attack(actor);return false;} // 被闪避、格挡或暂停取消后的释放无效
    (*actor.combat).attack_input_held_=false;
    if(can_release_prepare(actor,channel)){(*actor.combat).attack_released_hold_s_=(*actor.combat).attack_hold_s_;(*actor.combat).attack_release_pending_=true;return true;}
    const bool heavy=heavy_release(actor.combat->attack_hold_s_,ctx_.config_.attack_hold_threshold_s,queries_.entry_attack(actor,true,channel)!=nullptr);
    const auto target=(*actor.combat).attack_press_target_;
    // 前一个短按已释放但还在接敌/准备时，也允许保存一次后继攻击。
    (*actor.combat).attack_hold_s_=0;(*actor.combat).attack_press_target_=0;
    return primary_action(actor,target,heavy,channel);
}

bool AbilityActions::release_ready(const ActorRuntime& actor) const {
    return nautilus::release_ready(actor.state.body().timeline.elapsed(),queries_.has_projectile(actor.combat->attack_gear_),ctx_.config_.attack_prepare_min_s);
}

void AbilityActions::update_attack_prepare(ActorRuntime& actor, double dt,bool approaching) {
    if(!queries_.preparing_attack(actor))return;
    if(approaching)return; // 走到目标前才开始准备姿态
    actor.state.body().timeline.advance(dt);
    if(!actor.combat->attack_release_pending_||!release_ready(actor))return;
    const auto target=actor.combat->attack_press_target_;
    const auto allowed=queries_.target_admission(actor.id,target);
    if(!allowed){
        const ActorCommand release{attack_release_command(actor.combat->attack_channel_),target,{},actor.id};
        report_action(actor,release,allowed,NAUTILUS_ACTION_COMMIT);
        if(allowed.status==ActionRequestStatus::rejected)cancel_attack(actor);
        return;
    }
    const auto [definition,combo]=queries_.release_attack(actor,queries_.preparation_hold(actor));
    const double prefix=queries_.preparation_fraction(actor);
    actor.state.body().timeline.cancel();
    const bool started=definition&&start_weapon_attack(actor,*definition,(*actor.combat).attack_press_target_,combo,true,prefix,actor.combat->attack_channel_);
    if(!started)cancel_attack(actor);
    else{
        // 已缓存的下一击及尚未松开的下一次按键保留，当前释放数据清空。
        (*actor.combat).attack_release_pending_=false;(*actor.combat).attack_released_hold_s_=0;
        if(!(*actor.combat).attack_input_held_){(*actor.combat).attack_hold_s_=0;(*actor.combat).attack_press_target_=0;}
    }
}

CommandGate AbilityActions::attack_gate(const ActorRuntime& actor,const AttackDefinition& definition,InputChannel channel) const {
    if(queries_.buffered_dodge(actor))return {};
    const auto rule=queries_.attack_rule(definition);
    if(queries_.preparing_attack(actor))return {rule,actor.combat->attack_release_pending_?Admission::buffer:Admission::reject};
    const double remaining=queries_.attack_remaining(actor);
    if(remaining>0){
        const auto* current=actor.combat->attack_definition_;
        return {rule,current&&current->buffer_s>0&&remaining<=current->buffer_s+1e-9?Admission::buffer:Admission::reject};
    }
    return weapon_gate(actor,definition,channel,false,actor.state);
}

ActionRequestResult AbilityActions::primary_action(ActorRuntime& actor, uint64_t locked_id,bool heavy,InputChannel channel) {
    const auto* definition=queries_.entry_attack(actor,heavy,channel);
    if(!definition)return false;
    if(const auto admission=queries_.target_admission(actor.id,locked_id);!admission)return admission;
    const auto admission=attack_gate(actor,*definition,channel).decide(queries_.actor_tags(actor));
    if(admission==Admission::buffer){
        const auto item=queries_.attack_item(actor,channel);
        return actor.state.body().buffer.offer(ActorCommand{attack_command(channel,heavy),locked_id,{},actor.id,item},ctx_.action_policies_.attack.priority);
    }
    return admission==Admission::start&&start_weapon_attack(actor,*definition,locked_id,1,false,0.,channel);
}

AbilityTick AbilityActions::advance_weapon(ActorRuntime& actor,double dt,bool approaching) {
    AbilityTick result{};result.execution=queries_.execution(actor);
    if(!actor.combat||actor.status.staggered())return result;
    auto& timeline=actor.state.body().timeline;
    bool released_projectile=false;
    if(queries_.preparing_attack(actor)){
        update_attack_prepare(actor,dt,approaching);
        result.execution=queries_.execution(actor);
        released_projectile=timeline.id()==NAUTILUS_PRIMARY_ACTION&&result.execution.kind==AbilityKind::projectile;
        if(!released_projectile)return result;
        // 弓箭松键进入有效段的同一固定步发出请求，不额外积分第二次动作时钟。
    }
    if(timeline.id()!=NAUTILUS_PRIMARY_ACTION||timeline.complete())return result;
    auto& c=*actor.combat;
    result.serial=timeline.serial();result.previous=result.elapsed=timeline.elapsed();
    const double end=c.attack_windup_+c.attack_active_;
    const double next=std::min(timeline.duration(),result.previous+(released_projectile?0.:dt));
    const bool will_be_active=!approaching&&result.previous<end-1e-9&&next>=c.attack_windup_-1e-9;
    std::optional<ActorAimFacts> aim;
    if(will_be_active&&!c.effect_started_&&result.execution.kind==AbilityKind::projectile){
        aim=resolve_actor_aim(actor,result.execution,ctx_.weapon_system_,ctx_.world_);
        if(!aim){
            // 信息不足必须停在发射边界之前；不消费蓄力、不猜测方向、不进入恢复段。
            if(!ctx_.world_.partial_world)throw std::logic_error("missing projectile world facts");
            report_action(actor,{attack_command(c.attack_channel_,c.attack_heavy_),c.projectile_target_,{},actor.id},
                ActionRequestStatus::awaiting_authority,NAUTILUS_ACTION_COMMIT);
            return result;
        }
    }
    if(!released_projectile)timeline.advance(dt,approaching);
    result.elapsed=timeline.elapsed();
    result.active_window=will_be_active&&result.elapsed>=c.attack_windup_-1e-9;
    result.last_active=result.active_window&&result.elapsed>=end-1e-9;
    if(result.active_window&&!c.effect_started_){
        // 一次性效果消费由 AbilityActions 独占，WorldQuery 与权威执行器均不得改写该状态。
        c.effect_started_=true;
        result.first_active=true;
        if(aim){
            c.action_direction_=action_direction(aim->origin,aim->point);
            const auto direction=valid_unit(c.action_direction_)?c.action_direction_:actor.pose.f;
            result.projectile=AbilityTick::Projectile{aim->origin,direction,aim->point,c.projectile_charge_};
            c.aim_ray_.reset();
        }
    }
    return result;
}

void AbilityActions::finish_ability(ActorRuntime& owner) {
    if(!owner.combat)return;
    auto& combat=*owner.combat;auto& timeline=owner.state.body().timeline;
    if(timeline.id()!=NAUTILUS_PRIMARY_ACTION||!timeline.complete())return;
    // 完成事件与下一段原子衔接；旧输入不得跨装备实例执行。
    combat.attack_debug_.status=NAUTILUS_DEBUG_FINISHED;
    if(queries_.melee_target_index(owner))combat.attack_debug_.target_distance_m=queries_.distance(owner.pose.p,ctx_.actors_[*queries_.melee_target_index(owner)].pose.p);
    combat.last_attack_debug_=combat.attack_debug_;
    timeline.finish();
    if(owner.pending_item)clear_attack_buffer(owner);
    else consume_buffered_attack(owner);
    if(!timeline.active()&&queries_.buffered_attack(owner))return; // 未知目标的已缓存命令保留原动作定义
    if(!owner.pending_item&&!timeline.active()&&combat.attack_input_held_&&!queries_.buffered_dodge(owner)&&!queries_.buffered_attack(owner)){
        const auto target=combat.attack_press_target_;
        const auto known=target&&target!=UINT64_MAX?queries_.attack_permission(owner.id,target):std::optional<bool>{true};
        if(known&&(!*known||!begin_attack_prepare(owner,target,true)))clear_attack_input(owner);
    }
    if(!timeline.active()&&!queries_.buffered_attack(owner)){
        combat.action_direction_={};
        combat.attack_definition_=nullptr;combat.attack_item_=0;combat.attack_gear_=0;
        owner.attack_motion.cancel();combat.melee_target_.reset();combat.gather_target_.reset();
    }
}

void AbilityActions::tick_attack_hold(ActorRuntime& actor,double dt) {
    if((*actor.combat).attack_input_held_){
        const auto channel=actor.combat->attack_input_channel_;const auto gear=queries_.attack_gear(actor,channel);
        const auto* definition=queries_.attack_item(actor,channel)==actor.combat->attack_input_item_?(queries_.preparing_attack(actor)?(*actor.combat).attack_definition_:queries_.entry_attack(actor,false,channel)):nullptr;
        if(!definition||!queries_.attack_rule(*definition,true).permits(queries_.actor_tags(actor))){if(queries_.preparing_attack(actor))cancel_attack(actor);else clear_attack_input(actor);}
        else (*actor.combat).attack_hold_s_=attack_hold((*actor.combat).attack_hold_s_,dt,queries_.has_projectile(gear)?queries_.projectile_draw(gear):ctx_.config_.attack_charge_max_s);
    }
}
}
