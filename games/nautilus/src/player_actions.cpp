#include "nautilus/systems/action_system.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}

// 游戏动作编排：Action 模块拥有时钟与缓冲，业务负责定义、资源和具体副作用。
const AttackDefinition* ActionSystem::entry_attack(uint32_t gear,bool heavy) const noexcept{
    // 以实际穿戴的物品解析动作集；换装成功后下一次请求自然读取新能力。
    return ability_system_.resolve(NAUTILUS_PLAYER,weapon_system_.moveset_index(gear),heavy).attack;
}
bool ActionSystem::spend_stamina(ActorRuntime& actor,double amount){
    const auto player=value(characters_.get_snapshot(actor.id));
    if(player.stamina+1e-6<amount)return false;
    if(amount>0){
        value(characters_.apply_stamina_delta(player.id,-static_cast<float>(amount)));
        if(actor.combat)actor.combat->stamina_regen_delay_=config_.stamina_regen_delay_s;
    }
    return true;
}
double ActionSystem::attack_remaining()const noexcept{return attack_remaining(player_actor());}
double ActionSystem::attack_remaining(const ActorRuntime& actor)const noexcept{
    const auto& t=actor.state.body().timeline;
    if(t.id()==NAUTILUS_ATTACK_PRESS)return std::max(.02,t.remaining());
    return t.id()==NAUTILUS_PRIMARY_ACTION?t.remaining():0.;
}
double ActionSystem::dodge_elapsed(const ActorRuntime& actor) const noexcept{
    const auto& t=actor.state.body().timeline;
    return t.id()==NAUTILUS_DODGE_FORWARD||t.id()==NAUTILUS_STEP_EVADE?t.elapsed():-1.;
}
bool ActionSystem::buffered_attack(const ActorRuntime& actor) const noexcept{
    const auto* entry=actor.state.body().buffer.peek();
    return entry&&is_attack_command(entry->payload.kind);
}
bool ActionSystem::buffered_dodge(const ActorRuntime& actor) const noexcept{
    const auto* entry=actor.state.body().buffer.peek();
    return entry&&(entry->payload.kind==NAUTILUS_DODGE_FORWARD||entry->payload.kind==NAUTILUS_STEP_EVADE);
}
void ActionSystem::clear_attack_buffer(ActorRuntime& actor) noexcept{
    if(buffered_attack(actor))actor.state.body().buffer.clear();
}
uint32_t ActionSystem::attack_cancel_mask(const ActorRuntime& actor) const noexcept{
    if(preparing_attack(actor))return NAUTILUS_CANCEL_DODGE|NAUTILUS_CANCEL_GUARD;
    if(!actor.combat||!(*actor.combat).attack_definition_||attack_remaining(actor)<=0)return 0;
    const auto& t=actor.state.body().timeline;
    const auto mask=(*actor.combat).attack_definition_->cancel_actions;
    // 具体窗口由动作配置换算，通用模块统一判定左闭右开边界。
    const std::array<gamekit::action::CancelWindow,3> windows{{
        {(*actor.combat).attack_definition_->cancel_windup?mask&uint32_t(NAUTILUS_CANCEL_GUARD):0u,0.,(*actor.combat).attack_windup_},
        {mask&~uint32_t(NAUTILUS_CANCEL_DODGE),t.duration()-(*actor.combat).attack_definition_->cancel_recovery_s,t.duration()},
        {mask&uint32_t(NAUTILUS_CANCEL_DODGE),0.,t.duration()*config_.attack_dodge_cancel_phase}
    }};
    auto allowed=gamekit::action::cancel_mask(t.elapsed(),windows);
    if((*actor.combat).melee_step_m_>0)allowed|=mask&NAUTILUS_CANCEL_DODGE;
    return allowed;
}
bool ActionSystem::can_cancel_attack(const ActorRuntime& actor, uint32_t action) const noexcept{
    if(attack_remaining(actor)<=0)return true;
    // 业务判断与快照共用取消窗口，不在每步复制动作字符串。
    return (attack_cancel_mask(actor)&action)!=0;
}
void ActionSystem::begin_combat_debug(ActorRuntime& actor) noexcept{
    const auto serial=(*actor.combat).attack_debug_.serial+1;
    (*actor.combat).attack_debug_={};(*actor.combat).attack_debug_.serial=serial;(*actor.combat).attack_debug_.status=NAUTILUS_DEBUG_RUNNING;
    (*actor.combat).attack_debug_.attack_range_m=attack_range(actor);
}
void ActionSystem::cancel_attack(ActorRuntime& actor) noexcept{
    if(!actor.combat)return;
    (*actor.combat).bow_sight_.reset();
    if((*actor.combat).attack_debug_.status==NAUTILUS_DEBUG_RUNNING){
        (*actor.combat).attack_debug_.status=NAUTILUS_DEBUG_CANCELLED;
        if(melee_target_index(actor))(*actor.combat).attack_debug_.target_distance_m=distance(actor.pose.p,actors_[*melee_target_index(actor)].pose.p);
        (*actor.combat).last_attack_debug_=(*actor.combat).attack_debug_;
    }
    if(actor.state.body().timeline.id()==NAUTILUS_PRIMARY_ACTION||preparing_attack(actor))actor.state.body().timeline.cancel();
    clear_attack_input(actor);
    (*actor.combat).melee_step_m_=0;(*actor.combat).melee_target_.reset();(*actor.combat).gather_target_.reset();(*actor.combat).attack_hits_.clear();
    (*actor.combat).attack_definition_=nullptr;(*actor.combat).attack_gear_=0;(*actor.combat).attack_item_=0;(*actor.combat).projectile_target_=0;clear_attack_buffer(actor);(*actor.combat).combo_step_=0;
    (*actor.combat).attack_resolved_=(*actor.combat).attack_heavy_=(*actor.combat).attack_counter_=(*actor.combat).attack_landed_=false;
}
bool ActionSystem::start_weapon_attack(ActorRuntime& actor,const AttackDefinition& definition,ActorId locked_id,uint32_t combo_step,bool prepared,double prefix,InputChannel channel){
    if(!actor.combat||!actor.id||(locked_id&&locked_id!=UINT64_MAX&&!can_attack(actor.id,locked_id)))return false;
    auto& combat=*actor.combat;
    const double duration=definition.windup_s+definition.active_s+definition.recovery_s;
    const auto tags=actor_tags(actor);
    const auto gear=attack_gear(actor,channel);const auto item=attack_item(actor,channel);
    if(!gear||!item||(prepared&&combat.attack_item_!=item)||!owns_action(gear,definition)||!actor.state.can_start(NAUTILUS_PRIMARY_ACTION,duration,attack_rule(definition),tags))return false;
    if(!spend_stamina(actor,definition.stamina_cost))return false;
    require(actor.start_action({NAUTILUS_PRIMARY_ACTION,locked_id,{},actor.id},duration,attack_rule(definition),tags),"start attack timeline");
    if(!prepared){combat.melee_step_m_=0;combat.melee_target_.reset();combat.gather_target_.reset();}
    combat.attack_definition_=&definition;combat.combo_step_=combo_step;
    combat.attack_gear_=gear;combat.attack_item_=item;combat.attack_channel_=channel;combat.projectile_target_=has_projectile(combat.attack_gear_)?locked_id:0;
    combat.attack_resolved_=false;combat.attack_heavy_=definition.heavy;combat.attack_landed_=false;combat.attack_hits_.clear();
    combat.attack_windup_=definition.windup_s;combat.attack_active_=definition.active_s;combat.attack_recovery_=definition.active_s+definition.recovery_s;
    combat.attack_damage_scale_=definition.damage_scale;combat.attack_impact_scale_=definition.impact_scale;
    combat.attack_counter_=combat.counter_left_>0&&!has_projectile(combat.attack_gear_);
    if(combat.attack_counter_){combat.attack_damage_scale_*=config_.counter_damage_scale;combat.counter_left_=0;}
    if(!prepared){
        const auto serial=combat.attack_debug_.serial+1;
        combat.attack_debug_={};combat.attack_debug_.serial=serial;combat.attack_debug_.status=NAUTILUS_DEBUG_RUNNING;
        combat.attack_debug_.attack_range_m=attack_range(actor);
    }
    if(!prepared&&!has_projectile(combat.attack_gear_))effects_.execute(effects_.user,{AbilityEffectKind::select_target,actor.id,locked_id});
    if(prepared){
        // 从已展示的准备进度继续，绝不从动画起点重新播放前摇。
        actor.state.body().timeline.advance(definition.windup_s*std::clamp(prefix,0.,.85));
        if(definition.heavy)combat.attack_damage_scale_*=std::lerp(1.,std::max(1.,config_.attack_charge_damage_max/definition.damage_scale),
            std::clamp(((combat.attack_release_pending_?combat.attack_released_hold_s_:combat.attack_hold_s_)-config_.attack_hold_threshold_s)/(config_.attack_charge_max_s-config_.attack_hold_threshold_s),0.,1.));
    }
    if(has_projectile(combat.attack_gear_)&&prepared){
        effects_.execute(effects_.user,{AbilityEffectKind::launch_projectile,actor.id,locked_id,std::clamp((combat.attack_release_pending_?combat.attack_released_hold_s_:combat.attack_hold_s_)/projectile_draw(combat.attack_gear_),0.,1.)});
        actor.state.body().timeline.advance(std::max(0.,combat.attack_windup_-actor.state.body().timeline.elapsed()));
    }
    if(actor.id==actors_.player().id)effects_.say(effects_.user,NAUTILUS_SWING);
    return true;
}
void ActionSystem::consume_buffered_attack(ActorRuntime& actor){
    if(!actor.combat)return;
    auto& combat=*actor.combat;
    if(!buffered_attack(actor)||actor.state.body().timeline.active())return;
    const auto next=*actor.state.body().buffer.take();
    if(next.actor_id!=actor.id)return;
    const auto channel=attack_channel(next.kind);const bool heavy=is_heavy_command(next.kind);
    const auto item=attack_item(actor,channel);
    if(!item||item!=next.source_item)return;
    // 连段只能继承同一通道、同一装备实例的动作定义。
    const auto* definition=!heavy&&combat.attack_channel_==channel&&combat.attack_item_==item&&combat.attack_definition_&&!combat.attack_definition_->next_action.empty()
        ?next_attack(*combat.attack_definition_):nullptr;
    const uint32_t next_step=definition?combat.combo_step_+1:1;
    if(!definition)definition=entry_attack(actor,heavy,channel);
    if(definition)start_weapon_attack(actor,*definition,next.locked_id,next_step,false,0.,channel);
}
bool ActionSystem::preparing_attack(const ActorRuntime& actor) const noexcept{return actor.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS;}
void ActionSystem::clear_attack_input(ActorRuntime& actor) noexcept{
    (*actor.combat).attack_input_held_=(*actor.combat).attack_release_pending_=false;(*actor.combat).attack_hold_s_=(*actor.combat).attack_released_hold_s_=(*actor.combat).attack_approach_s_=0;(*actor.combat).attack_press_target_=0;(*actor.combat).attack_input_item_=0;
}
bool ActionSystem::begin_attack_prepare(ActorRuntime& actor, uint64_t locked_id,bool chain){
    auto& combat=*actor.combat;
    const auto channel=combat.attack_input_held_?combat.attack_input_channel_:InputChannel::primary;
    const auto gear=attack_gear(actor,channel);const auto item=attack_item(actor,channel);
    if(!gear||!item||(combat.attack_input_held_&&item!=combat.attack_input_item_))return false;
    const auto* definition=entry_attack(actor,false,channel);
    uint32_t combo=1;
    if(chain&&combat.attack_channel_==channel&&combat.attack_item_==item&&(*actor.combat).attack_definition_&&owns_action(gear,*(*actor.combat).attack_definition_)&&!(*actor.combat).attack_definition_->next_action.empty()){
        if(const auto* next=next_attack(*(*actor.combat).attack_definition_)){definition=next;combo=(*actor.combat).combo_step_+1;}
    }
    if(!definition||buffered_dodge(actor)||!actor.state.can_start(NAUTILUS_ATTACK_PRESS,config_.attack_charge_max_s,attack_rule(*definition,true),actor_tags(actor)))return false;
    if(!actor.start_action({NAUTILUS_ATTACK_PRESS,locked_id,{},actor.id},config_.attack_charge_max_s,attack_rule(*definition,true),actor_tags(actor)))return false;
    (*actor.combat).melee_step_m_=0;(*actor.combat).melee_target_.reset();(*actor.combat).gather_target_.reset();(*actor.combat).attack_hits_.clear();
    (*actor.combat).attack_definition_=definition;combat.attack_gear_=gear;combat.attack_item_=item;combat.attack_channel_=channel;combat.combo_step_=combo;
    (*actor.combat).attack_heavy_=(*actor.combat).attack_counter_=(*actor.combat).attack_resolved_=(*actor.combat).attack_landed_=false;
    (*actor.combat).attack_approach_s_=0;begin_combat_debug(actor);
    if(!has_projectile((*actor.combat).attack_gear_))effects_.execute(effects_.user,{AbilityEffectKind::select_target,actor.id,locked_id});
    return true;
}
bool ActionSystem::attack_press(ActorRuntime& actor, uint64_t locked_id,InputChannel channel){
    if(locked_id&&locked_id!=UINT64_MAX&&!can_attack(actor.id,locked_id))return false;
    const auto gear=attack_gear(actor,channel);const auto item=attack_item(actor,channel);
    if(!gear||!item||(has_projectile(gear)&&actor.state.body().timeline.active()))return false;
    if(preparing_attack(actor)&&actor.combat->attack_channel_!=channel)return false;
    const auto* definition=entry_attack(actor,false,channel);
    if(switching(actor)||(*actor.combat).attack_input_held_||buffered_dodge(actor)||
       !definition||!attack_rule(*definition,true).permits(actor_tags(actor)))return false;
    (*actor.combat).attack_input_held_=true;(*actor.combat).attack_input_channel_=channel;(*actor.combat).attack_input_item_=item;(*actor.combat).attack_hold_s_=0;(*actor.combat).attack_press_target_=locked_id;
    // 已提交的挥击不能被下一次按下打断；释放时进入原有单槽连击缓冲。
    if(!actor.state.body().timeline.active()&&!begin_attack_prepare(actor,locked_id)){clear_attack_input(actor);return false;}
    return true;
}
bool ActionSystem::attack_release(ActorRuntime& actor,InputChannel channel){
    if(!(*actor.combat).attack_input_held_||(*actor.combat).attack_input_channel_!=channel)return false;
    if(attack_item(actor,channel)!=actor.combat->attack_input_item_){cancel_attack(actor);return false;} // 被闪避、格挡或暂停取消后的释放无效
    (*actor.combat).attack_input_held_=false;
    if(preparing_attack(actor)&&!(*actor.combat).attack_release_pending_){(*actor.combat).attack_released_hold_s_=(*actor.combat).attack_hold_s_;(*actor.combat).attack_release_pending_=true;return true;}
    const bool heavy=(*actor.combat).attack_hold_s_+1e-9>=config_.attack_hold_threshold_s&&entry_attack(actor,true,channel)!=nullptr;
    const auto target=(*actor.combat).attack_press_target_;
    // 前一个短按已释放但还在接敌/准备时，也允许保存一次后继攻击。
    (*actor.combat).attack_hold_s_=0;(*actor.combat).attack_press_target_=0;
    return primary_action(actor,target,heavy,channel);
}
double ActionSystem::preparation_fraction(const ActorRuntime& actor) const noexcept{
    if(!preparing_attack(actor))return 0;
    if(has_projectile((*actor.combat).attack_gear_))return std::clamp(preparation_hold(actor)/projectile_draw((*actor.combat).attack_gear_),0.,1.);
    const double settle=std::clamp(actor.state.body().timeline.elapsed()/config_.attack_prepare_min_s,0.,1.);
    const double charge=std::clamp(preparation_hold(actor)/config_.attack_charge_max_s,0.,1.);
    // 至少完成一次短准备；蓄力姿态始终停在有效命中之前。
    return .85*settle*std::max(.55,charge);
}
void ActionSystem::update_attack_prepare(ActorRuntime& actor, double dt,bool approaching){
    if(!preparing_attack(actor))return;
    if(approaching)return; // 走到目标前才开始准备姿态
    actor.state.body().timeline.advance(dt);
    if(melee_target_index(actor)){
        auto& player=actor;const auto& target=actors_[*melee_target_index(actor)];
        if(target.mode!=NAUTILUS_REST&&distance(player.pose.p,target.pose.p)>.001&&
           distance(player.pose.p,target.pose.p)<=config_.melee_assist_range_m&&visible(player.pose.p,target.pose.p)){
            const auto desired=toward(player.pose.p,target.pose.p);
            Pose right=player.pose;turn(right,std::numbers::pi/2);
            const auto angle=std::atan2(dot(right.f,desired),dot(player.pose.f,desired));
            turn(player.pose,std::clamp(angle,-config_.turn_speed*dt*3.,config_.turn_speed*dt*3.));
        }
        (*actor.combat).swing_from_=(*actor.combat).swing_toward_=player.pose.f;
    }
    if(!(*actor.combat).attack_release_pending_||(!has_projectile((*actor.combat).attack_gear_)&&actor.state.body().timeline.elapsed()+1e-9<config_.attack_prepare_min_s))return;
    const auto* definition=(*actor.combat).attack_definition_;
    uint32_t combo=(*actor.combat).combo_step_;
    if(preparation_hold(actor)+1e-9>=config_.attack_hold_threshold_s)
        if(const auto* heavy=entry_attack((*actor.combat).attack_gear_,true)){definition=heavy;combo=1;}
    const double prefix=preparation_fraction(actor);
    actor.state.body().timeline.cancel();
    const bool started=definition&&start_weapon_attack(actor,*definition,(*actor.combat).attack_press_target_,combo,true,prefix,actor.combat->attack_channel_);
    if(!started)cancel_attack(actor);
    else{
        // 已缓存的下一击及尚未松开的下一次按键保留，当前释放数据清空。
        (*actor.combat).attack_release_pending_=false;(*actor.combat).attack_released_hold_s_=(*actor.combat).attack_approach_s_=0;
        if(!(*actor.combat).attack_input_held_){(*actor.combat).attack_hold_s_=0;(*actor.combat).attack_press_target_=0;}
    }
}
bool ActionSystem::primary_action(ActorRuntime& actor, uint64_t locked_id,bool heavy,InputChannel channel){
    const auto* definition=entry_attack(actor,heavy,channel);const auto item=attack_item(actor,channel);
    if(locked_id&&locked_id!=UINT64_MAX&&!can_attack(actor.id,locked_id))return false;
    if(!definition||buffered_dodge(actor)||!attack_rule(*definition).permits(actor_tags(actor)))return false;
    if(preparing_attack(actor)){
        if((*actor.combat).attack_release_pending_){actor.state.body().buffer.offer(ActorCommand{attack_command(channel,heavy),locked_id,{},actor.id,item},action_policies_.attack.priority);return true;}
        return false;
    }
    if(attack_remaining(actor)>0){
        // buffer_s 表示允许缓存时的最大剩余攻击时间，默认覆盖完整攻击周期。
        // 接敌冻结 swing，已缓存输入随当前动作保留；多次点击不无限排队或重复消耗体力。
        if((*actor.combat).attack_definition_&&(*actor.combat).attack_definition_->buffer_s>0&&
           attack_remaining(actor)<=(*actor.combat).attack_definition_->buffer_s+1e-9)
            {actor.state.body().buffer.offer(ActorCommand{attack_command(channel,heavy),locked_id,{},actor.id,item},action_policies_.attack.priority);return true;}
        return false;
    }
    return start_weapon_attack(actor,*definition,locked_id,1,false,0.,channel);
}
AbilityTick ActionSystem::advance_weapon(ActorRuntime& actor,double dt,bool approaching){
    AbilityTick result{};result.execution=execution(actor);
    if(!actor.combat||actor.status.staggered())return result;
    if(preparing_attack(actor)){update_attack_prepare(actor,dt,approaching);return result;}
    auto& timeline=actor.state.body().timeline;
    if(timeline.id()!=NAUTILUS_PRIMARY_ACTION||timeline.complete())return result;
    result.serial=timeline.serial();result.previous=timeline.elapsed();
    timeline.advance(dt,approaching);result.elapsed=timeline.elapsed();
    const auto& c=*actor.combat;
    result.active_window=!approaching&&result.previous<c.attack_windup_+c.attack_active_-1e-9&&result.elapsed>=c.attack_windup_-1e-9;
    return result;
}
void ActionSystem::finish_ability(ActorRuntime& owner){
    if(!owner.combat)return;
    auto& combat=*owner.combat;auto& timeline=owner.state.body().timeline;
    if(timeline.id()!=NAUTILUS_PRIMARY_ACTION||!timeline.complete())return;
    // 完成事件与下一段原子衔接；旧输入不得跨装备实例执行。
    combat.attack_debug_.status=NAUTILUS_DEBUG_FINISHED;
    if(melee_target_index(owner))combat.attack_debug_.target_distance_m=distance(owner.pose.p,actors_[*melee_target_index(owner)].pose.p);
    combat.last_attack_debug_=combat.attack_debug_;
    timeline.finish();
    if(owner.pending_item)clear_attack_buffer(owner);
    else consume_buffered_attack(owner);
    if(!owner.pending_item&&!timeline.active()&&combat.attack_input_held_&&!buffered_dodge(owner)){
        if(!begin_attack_prepare(owner,combat.attack_press_target_,true))clear_attack_input(owner);
    }
    if(!timeline.active()){
        combat.attack_definition_=nullptr;combat.attack_item_=0;combat.attack_gear_=0;
        combat.melee_step_m_=0;combat.melee_target_.reset();combat.gather_target_.reset();combat.attack_hits_.clear();
    }
}
uint32_t ActionSystem::player_action_mode(const ActorRuntime& actor) const noexcept{
    if(actor.status.staggered())return NAUTILUS_PLAYER_STAGGER;
    if(dodge_elapsed(actor)>=0)return NAUTILUS_PLAYER_DODGE;
    if(attack_remaining(actor)>0)return NAUTILUS_PLAYER_ATTACK;
    if(actor.height_>0||actor.vertical_speed_>0)return NAUTILUS_PLAYER_AIRBORNE;
    if(actor.stance_==NAUTILUS_GUARD)return NAUTILUS_PLAYER_GUARD;
    return (*actor.control).walk_||(*actor.control).steer_?NAUTILUS_PLAYER_MOVE:NAUTILUS_PLAYER_IDLE;
}
void ActionSystem::press_jump(ActorRuntime& actor){
    (*actor.control).air_jump_press_=actor.height_>0||actor.vertical_speed_!=0;
    if(!(*actor.control).air_jump_press_||!(*actor.control).air_jump_ready_||!action_policies_.air_jump.permits(actor_tags(actor)))return;
    actor.vertical_speed_=config_.jump_speed;
    (*actor.control).air_jump_ready_=false;
}
void ActionSystem::jump(ActorRuntime& actor){
    // 起跳命令代表释放空格，先取出并清空蓄力，失败时也不保留旧输入。
    const double charge=std::clamp((*actor.control).jump_charge_s_/config_.jump_hold_max_s,0.,1.);
    (*actor.control).jump_charge_s_=0;
    // 空中按下已经处理，即使一直按到落地，松键也不再触发地面跳。
    if((*actor.control).air_jump_press_){(*actor.control).air_jump_press_=false;return;}
    if(buffered_dodge(actor))return;
    const auto admission=actor.state.arbitrate(action_policies_.jump,actor_tags(actor),attack_remaining(actor)>0,can_cancel_attack(actor,NAUTILUS_CANCEL_JUMP),false);
    if(admission==Admission::reject)return;
    if(admission==Admission::interrupt)cancel_attack(actor);
    // 蓄力只改变起跳初速度；竖直积分继续由现有运动执行器负责。
    actor.vertical_speed_=std::lerp(config_.jump_min_speed,config_.jump_speed,charge);
    (*actor.control).air_jump_ready_=true;
}
double ActionSystem::dodge_duration(const ActorRuntime& actor) const noexcept{
    return actor.state.body().timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_duration_s:config_.dodge_duration_s;
}
double ActionSystem::dodge_invulnerability(const ActorRuntime& actor) const noexcept{
    return actor.state.body().timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_invulnerable_s:config_.dodge_invulnerable_s;
}
bool ActionSystem::dodge(ActorRuntime& actor, uint32_t kind,std::optional<Vec3> direction){
    if(switching(actor)||guard_requested(actor)||((*actor.control).flags_&NAUTILUS_INPUT_CROUCH))return false;
    // 两种闪避共用一个槽。后半段、空中、硬直或已在闪避时，等待当前动作完成。
    const auto admission=actor.state.arbitrate(action_policies_.evade,actor_tags(actor),actor.state.body().timeline.active(),can_cancel_attack(actor,NAUTILUS_CANCEL_DODGE),true);
    if(admission==Admission::reject)return false;
    if(admission==Admission::buffer){
        actor.state.body().buffer.offer(ActorCommand{kind,0,direction,actor.id},action_policies_.evade.priority);
        return true;
    }
    const double cost=kind==NAUTILUS_STEP_EVADE?config_.step_dodge_stamina:config_.dodge_stamina;
    if(!spend_stamina(actor,cost))return false;
    // 成功开始才扣体力；已提交伤害保留，剩余命中与连击全部取消。
    cancel_attack(actor);actor.state.body().buffer.clear();
    auto& player=actor;
    Vec3 desired=direction?(dot(*direction,*direction)>0?*direction:scale(player.pose.f,-1)):player.pose.f;
    (*actor.control).dodge_direction_=toward(player.pose.p,desired);
    // 位移方向与业务朝向完全分离；翻滚的临时转身仅由表现层处理。
    const double duration=kind==NAUTILUS_STEP_EVADE?config_.step_dodge_duration_s:config_.dodge_duration_s;
    require(actor.start_action({kind,0,direction,actor.id},duration,action_policies_.evade,actor_tags(actor)),"start evade timeline");
    return true;
}
double ActionSystem::dodge_progress(const ActorRuntime& actor, double elapsed) const noexcept{
    const double t=std::clamp(elapsed/dodge_duration(actor),0.,1.);
    // 闪身使用平滑加减速；翻滚按真实动作的累计根位移比例推进。
    if(actor.state.body().timeline.id()==NAUTILUS_STEP_EVADE)return t*t*(3-2*t);
    const auto& curve=config_.dodge_curve;
    const double x=t*(curve.size()-1);
    const size_t i=static_cast<size_t>(x);
    if(i+1>=curve.size())return curve.back();
    return std::lerp(curve[i],curve[i+1],x-i);
}
void ActionSystem::process_action_requests(ActorRuntime& actor, double dt){
    if(!actor.control||!actor.combat||actor.mode==NAUTILUS_REST)return;
    if(dodge_elapsed(actor)>=0&&actor.state.body().timeline.complete())actor.state.body().timeline.finish();
    // 一次动作只保存一个后续闪避；已缓存时，本固定步新增的重复闪避全部丢弃。
    std::erase_if((*actor.control).actions_,[&](const ActorCommand& a){return a.actor_id!=actor.id;});
    const auto is_evade=[](const ActorCommand& a){return a.kind==NAUTILUS_DODGE_FORWARD||a.kind==NAUTILUS_STEP_EVADE;};
    const auto evade=std::find_if((*actor.control).actions_.begin(),(*actor.control).actions_.end(),is_evade);
    std::optional<ActorCommand> incoming;
    if(evade!=(*actor.control).actions_.end())incoming=*evade;
    std::erase_if((*actor.control).actions_,is_evade);
    const bool guarding=guard_requested(actor);
    if((guarding||((*actor.control).flags_&NAUTILUS_INPUT_CROUCH))&&buffered_dodge(actor))actor.state.body().buffer.clear();
    if(buffered_dodge(actor)){
        if(!actor.state.body().timeline.active()&&action_policies_.evade.permits(actor_tags(actor))){
            const auto next=*actor.state.body().buffer.take();if(next.actor_id==actor.id)dodge(actor,next.kind,next.dodge_direction);
        }
    }else if(incoming)dodge(actor,incoming->kind,incoming->dodge_direction);
    // 缓存闪避优先于攻击缓冲，且在后半段等待自然完成，不被普通移动/格挡抢占。
    if(guarding&&attack_remaining(actor)>0&&!buffered_dodge(actor)&&
        actor.state.arbitrate(action_policies_.guard,actor_tags(actor),true,can_cancel_attack(actor,NAUTILUS_CANCEL_GUARD),false)==Admission::interrupt)cancel_attack(actor);
    if(buffered_attack(actor)){
        if(guarding)clear_attack_buffer(actor);
        else if(attack_remaining(actor)<=0)consume_buffered_attack(actor);
    }
    // 本固定步有待处理动作时先不恢复体力，避免攻击开始帧既恢复又扣除。
    if((*actor.control).actions_.empty()&&attack_remaining(actor)<=0&&!buffered_attack(actor)&&!guarding&&dodge_elapsed(actor)<0&&
        !((*actor.control).walk_&&((*actor.control).flags_&NAUTILUS_INPUT_SPRINT))&&(*actor.combat).stamina_regen_delay_<=0){
        const auto player=value(characters_.get_snapshot(actor.id));
        if(player.stamina<player.effective_attributes.max_stamina)
            value(characters_.apply_stamina_delta(player.id,static_cast<float>(config_.stamina_regen_mps*dt)));
    }
    while(!(*actor.control).actions_.empty()){
        const auto action=(*actor.control).actions_.front();(*actor.control).actions_.pop_front();
        if(const auto request=decode_ability_request(action)){request_ability(*request);continue;}
        switch(action.kind){
            case NAUTILUS_JUMP:jump(actor);break;
            case NAUTILUS_JUMP_PRESS:press_jump(actor);break;
            case actor_switch_command:request_switch(actor,action.locked_id);break;
            default:if(actor.id==actors_.player().id)effects_.world_command(effects_.user,action);break;
        }
    }
    if((*actor.combat).attack_input_held_){
        const auto channel=actor.combat->attack_input_channel_;const auto gear=attack_gear(actor,channel);
        const auto* definition=attack_item(actor,channel)==actor.combat->attack_input_item_?(preparing_attack(actor)?(*actor.combat).attack_definition_:entry_attack(actor,false,channel)):nullptr;
        if(!definition||!attack_rule(*definition,true).permits(actor_tags(actor))){if(preparing_attack(actor))cancel_attack(actor);else clear_attack_input(actor);}
        else (*actor.combat).attack_hold_s_=std::min(has_projectile(gear)?projectile_draw(gear):config_.attack_charge_max_s,(*actor.combat).attack_hold_s_+dt);
    }
    // 地面按住只累计蓄力，松开命令在上面的动作处理阶段消费此前的时间。
    if(((*actor.control).flags_&NAUTILUS_INPUT_JUMP_HELD)&&!(*actor.control).air_jump_press_&&actor.height_<=0&&actor.vertical_speed_==0&&dodge_elapsed(actor)<0&&actor.status.guard_stun<=0&&
        !buffered_dodge(actor)&&!guard_requested(actor)&&!((*actor.control).flags_&NAUTILUS_INPUT_CROUCH)&&can_cancel_attack(actor,NAUTILUS_CANCEL_JUMP))
        (*actor.control).jump_charge_s_=std::min(config_.jump_hold_max_s,(*actor.control).jump_charge_s_+dt);
    else (*actor.control).jump_charge_s_=0;
    // 有缓冲的连击优先于普通移动取消，避免按方向键时丢掉下一段。
    if((*actor.control).walk_&&attack_remaining(actor)>0&&!buffered_attack(actor)&&!buffered_dodge(actor)&&can_cancel_attack(actor,NAUTILUS_CANCEL_MOVE))cancel_attack(actor);
}
}
