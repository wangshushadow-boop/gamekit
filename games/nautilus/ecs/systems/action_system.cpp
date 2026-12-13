#include "nautilus/ecs/systems/action_system.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include "nautilus/rules/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
}
nautilus_error ActionSystem::queue_switch(ActorRuntime& actor,uint64_t item){
    if(!equipment_.switch_slot(actor,item)&&
       !(item&&ctx_.world_.partial_world&&!ctx_.access_.item_gear(actor.id,item)))return NAUTILUS_DENIED;
    if(!actor.control||!actor.combat)return NAUTILUS_DENIED;
    return ActorInputController::submit_motion(actor,{}, {},0,actor_switch_command,item,false);
}
void ActionSystem::clear_actor_actions(ActorRuntime& actor) {
    abilities_.cancel_attack(actor);abilities_.stop_sustained(actor);
    actor.action.innate_target=0;
    if(actor.control){actor.control->actions_.clear();actor.control->walk_forward_.reset();}
    actor.jump_motion.jump_charge_s_=0;actor.requested_launch_velocity.reset();
    actor.action.pending_item=0;
    actor.action.state.reset();
}

void ActionSystem::apply_guard_stun(ActorRuntime& actor,double duration) {
    if(queries_.actor_tags(actor)&nautilus::action_tags::super_armor)return;
    timed::apply(actor.reaction.effects,timed::guard_stun,duration);
    if(actor.reaction.effects.contains(timed::guard_stun)&&ctx_.status_rules_.guard_stun_interrupts){
        // 普通格挡硬直取消攻击/换装，但不重新开启已消耗的完美格挡窗口。
        const auto guard=actor.combat?actor.combat->sustained:SustainedAbility{};
        clear_actor_actions(actor);
        if(actor.combat&&guard.kind==AbilityKind::guard){actor.combat->sustained=guard;actor.action.stance_=NAUTILUS_GUARD;}
    }
}

ActionRequestResult ActionSystem::target_admission(const AbilityRequest& request)const{
    if(request.intent!=AbilityIntent::activate&&request.intent!=AbilityIntent::press)return true;
    return queries_.target_admission(request.actor,request.target);
}
ActionRequestResult ActionSystem::request_ability(const AbilityRequest& request) {
    auto* source=ctx_.actors_.find(request.actor);
    if(!source||source->behavior.mode==NAUTILUS_REST)return false;
    auto& actor=*source;
    const auto facts=ctx_.access_.facts(actor.id);
    if(!facts)return ctx_.world_.partial_world?ActionRequestStatus::awaiting_authority:ActionRequestStatus::rejected;
    if(!facts->alive)return false;
    // 松键只消费本角色当前按住的通道；目标消失时也必须允许取消蓄力。
    if(request.intent==AbilityIntent::release)return actor.combat?abilities_.attack_release(actor,request.channel):ActionRequestResult(false);
    if(request.intent==AbilityIntent::cancel_prepare){
        if(!actor.combat)return false;
        if(queries_.preparing_attack(actor)||actor.attack_motion.approaching()){abilities_.cancel_attack(actor);return true;}
        if(actor.combat->attack_input_held_){abilities_.clear_attack_input(actor);return true;}
        return false; // 已提交的正式攻击只能走原有取消窗口
    }
    if(request.intent==AbilityIntent::gather){
        // 直接采集是原有世界交互能力，无武器要求；同样经过存活、落地、动作互斥门禁。
        if((request.resource_kind!=NAUTILUS_WOOD&&request.resource_kind!=NAUTILUS_STONE)||
            actor.action.state.body().active()||
            queries_.switching(actor)||!ctx_.action_policies_.attack.permits(queries_.actor_tags(actor)))return false;
        const auto resource=nearest_gather_resource(actor,ctx_.config_,ctx_.world_,request.resource_kind,false,ctx_.spatial_);
        if(!resource){
            if(ctx_.world_.partial_world)return ActionRequestStatus::awaiting_authority;
            ctx_.effects_.say(ctx_.effects_.user,NAUTILUS_RESOURCE_MISSING);
            return false;
        }
        if(!ctx_.effects_.gather)return ActionRequestStatus::awaiting_authority;
        ctx_.effects_.gather(ctx_.effects_.user,actor.id,*resource);
        return true;
    }
    if(queries_.entry_attack(actor,request.intent==AbilityIntent::activate&&request.heavy,request.channel)){
        if(!actor.combat)return false;
        if(request.intent==AbilityIntent::press)return abilities_.attack_press(actor,request.target,request.channel);
        return abilities_.primary_action(actor,request.target,request.heavy,request.channel);
    }
    if(const auto target=target_admission(request);!target)return target;
    return request.intent==AbilityIntent::activate&&request.channel==InputChannel::primary&&!request.heavy&&
        !queries_.preferred_attack_gear(actor)&&abilities_.start_innate(request);
}

void ActionSystem::consume_guard(ActorRuntime& a,bool perfect,double impact_scale) {
    if(!queries_.guard_active(a))return;
    const auto& profile=*ctx_.weapon_system_.profile(a.combat->sustained.gear).guard;
    if(!ctx_.spend_stamina(a,perfect?profile.perfect_stamina:profile.stamina))return;
    if(perfect){
        a.combat->sustained.perfect_used=true;a.reaction.effects.remove_by_effect(timed::guard_stun);
        a.combat->counter_left_=ctx_.config_.perfect_counter_window_s;
    }else{
        apply_guard_stun(a,ctx_.config_.guard_stun_s*impact_scale);
        a.combat->counter_left_=ctx_.config_.counter_window_s;
    }
}

void ActionSystem::tick_actor_status(ActorRuntime& actor,double dt) noexcept {
    actor.reaction.effects.advance(dt);
    actor.reaction.poise_damage=std::max(0.,actor.reaction.poise_damage-ctx_.config_.poise_recovery_per_s*dt);
    if(actor.combat){auto& c=*actor.combat;c.counter_left_=std::max(0.,c.counter_left_-dt);c.stamina_regen_delay_=std::max(0.,c.stamina_regen_delay_-dt);}
}

void ActionSystem::pause(ActorRuntime& actor) {
    if(!actor.control||!actor.combat)return;
    auto& input=*actor.control;auto& combat=*actor.combat;
    actor.action.pending_item=0;if(queries_.switching(actor))actor.action.state.cancel(ActionGroup::equipment);
    combat.aim_ray_.reset();input.actions_.clear();actor.action.state.clear_buffer();input.walk_=input.steer_=0;input.walk_forward_.reset();input.movement_.reset();
    if(queries_.dodge_elapsed(actor)>=0)actor.action.state.cancel(ActionGroup::body);
    if(queries_.preparing_attack(actor)||actor.attack_motion.approaching())abilities_.cancel_attack(actor);else abilities_.clear_attack_input(actor);
    input.flags_=0;abilities_.stop_sustained(actor);actor.jump_motion.jump_charge_s_=0;
    actor.jump_motion.air_jump_press_=false;
    if(actor.action.stance_==NAUTILUS_DODGE||actor.action.stance_==NAUTILUS_STEP_DODGE||actor.action.stance_==NAUTILUS_GUARD)actor.action.stance_=NAUTILUS_WALK;
}

AttackMotionFacts ActionSystem::attack_motion_facts(const ActorRuntime& actor)const noexcept{
    if(!actor.combat)return {};
    const auto& c=*actor.combat;
    const auto& profile=ctx_.weapon_system_.profile(c.attack_gear_).attack;
    return {c.melee_target_.value_or(0),profile?profile->approach_distance_m:0.,
        std::max(ctx_.config_.melee_assist_range_m,attack_range(actor)),ctx_.config_.turn_speed,c.attack_windup_,
        attack_remaining(actor)>0,preparing_attack(actor)};
}
ActorMotionInput ActionSystem::motion_input(ActorRuntime& actor,ActorMotionFacts facts){
    ActorMotionInput result;
    result.attack=attack_motion_facts(actor);
    const auto active=execution(actor);
    if(active.kind==AbilityKind::contact_charge){
        result.exclusive_action=true;
        result.intent.blocked=status_rules().hit_stun_pauses&&actor.reaction.staggered();
        if(active.phase==AbilityPhase::active)
            result.action_motion={MotionSource::action,{},ctx_.config_.charge_speed*motion_step_s,motion_step_s,
                std::numeric_limits<double>::infinity(),false,false};
    }else if(actor.control&&actor.combat){
        result.continuous=true;
        result.intent=prepare_motion(actor,motion_step_s,facts.walk_speed,facts.environment_scale,has_projectile(movement_attack_gear(actor)));
        result.dodge=begin_dodge_step(actor,motion_step_s);
    }else{
        result.intent.speed=facts.walk_speed;result.intent.environment_scale=facts.environment_scale;
        result.intent.blocked=status_rules().hit_stun_pauses&&actor.reaction.staggered();
    }
    return result;
}
bool ActionSystem::prepare_weapon(ActorRuntime& actor,bool approaching){
    const auto active=execution(actor);auto& c=*actor.combat;
    if(active.kind==AbilityKind::none||active.phase==AbilityPhase::approach||approaching)c.action_direction_={};
    else if(active.tracks_direction()&&active.gear&&(!c.effect_started_||active.kind==AbilityKind::aim)&&ctx_.world_.geometry){
        if(const auto aim=resolve_actor_aim(actor,active,ctx_.weapon_system_,ctx_.world_))c.action_direction_=action_direction(aim->origin,aim->point);
    }
    if(!active.is_weapon()||actor.reaction.staggered())return approaching;
    const auto missing=[&](ActorId target){return target&&target!=UINT64_MAX&&
        (!ctx_.world_.target||!ctx_.world_.target(ctx_.world_.user,actor,target));};
    if(ctx_.world_.partial_world&&((active.kind==AbilityKind::projectile&&!c.effect_started_&&missing(active.target))||
       (preparing_attack(actor)&&missing(c.preparation_target()))))return true;
    return approaching;
}
MotionIntent ActionSystem::prepare_motion(ActorRuntime& actor,double dt,double walk_speed,double environment_scale,bool projectile){
    const auto& c=ctx_.config_;auto& input=*actor.control;
    actor.action.stance_=NAUTILUS_WALK;
    const auto sustained=update_sustained(actor,dt);
    const auto tags=actor_tags(actor);
    uint32_t allowed=sustained==AbilityKind::guard?uint32_t(NAUTILUS_INPUT_PRIMARY):0u;
    if ((input.flags_ & NAUTILUS_INPUT_CROUCH) && (tags & action_tags::grounded)) allowed |= NAUTILUS_INPUT_CROUCH;
    if ((input.flags_ & NAUTILUS_INPUT_SPRINT) && policies().sprint.permits(tags)) allowed |= NAUTILUS_INPUT_SPRINT;
    actor.action.stance_=movement_stance(allowed,input.walk_>0);
    if(actor.action.stance_==NAUTILUS_SPRINT&&!spend_stamina(actor,c.sprint_stamina_per_s*dt))actor.action.stance_=NAUTILUS_WALK;
    const bool aiming=projectile&&sustained==AbilityKind::aim;
    const auto speed=stance_speed(actor.action.stance_,aiming,walk_speed,c.sprint_speed,c.crouch_speed);
    return {input.movement_,input.facing_,input.walk_,input.steer_,speed,movement_scale(actor,aiming),
        c.turn_speed,environment_scale,actor.reaction.staggered()};
}

DodgeMotion ActionSystem::begin_dodge_step(ActorRuntime& actor,double dt){
    if(actor.reaction.staggered()||dodge_elapsed(actor)<0)return {};
    const auto& timeline=actor.action.state.body();
    auto& input=*actor.control;
    const bool step=timeline.id()==NAUTILUS_STEP_EVADE;
    DodgeMotion dodge{step?gamekit::movement::Curve::smooth:gamekit::movement::Curve::sampled,timeline.elapsed(),dodge_duration(actor),input.dodge_distance_m_,
        input.dodge_direction_,input.dodge_curve_};
    actor.action.stance_=step?NAUTILUS_STEP_DODGE:NAUTILUS_DODGE;
    actor.action.state.advance(ActionGroup::body, dt);
    return dodge;
}

void ActionSystem::process_action_requests(ActorRuntime& actor, double dt) {
    if(!actor.control)return;
    actor.control->results_.clear();
    if(actor.behavior.mode==NAUTILUS_REST)return;
    // 输入可独立存在。缺少动作所需组件时逐条拒绝，不在系统遍历中隐式装配。
    if(!actor.combat){
        for(const auto& command:actor.control->actions_)report_action(actor,command,false);
        actor.control->actions_.clear();
        return;
    }
    if(queries_.dodge_elapsed(actor)>=0&&actor.action.state.body().complete())actor.action.state.finish(ActionGroup::body);
    // 同一固定步真实处理每条请求；拒绝、缓存、待确认不能在入队时伪装为成功。
    const auto report=[&](const ActorCommand& command,ActionRequestResult result){report_action(actor,command,result);};
    auto& queue=actor.control->actions_;
    std::optional<ActorCommand> incoming;
    std::erase_if(queue,[&](const ActorCommand& a){
        if(a.actor_id!=actor.id){report(a,false);return true;}
        if(a.kind!=NAUTILUS_DODGE_FORWARD&&a.kind!=NAUTILUS_STEP_EVADE)return false;
        if(incoming)report(a,false);else incoming=a;
        return true;
    });
    const bool guarding=queries_.guard_requested(actor);
    if((guarding||(actor.control->flags_&NAUTILUS_INPUT_CROUCH))&&queries_.buffered_dodge(actor))actor.action.state.clear_buffer();
    if(queries_.buffered_dodge(actor)){
        if(incoming)report(*incoming,false);
        if(!actor.action.state.body().active()&&ctx_.action_policies_.evade.permits(queries_.actor_tags(actor))){
            const auto next=*actor.action.state.take_command();
            if(next.actor_id==actor.id)report_action(actor,next,locomotion_.dodge(actor,next.kind,next.dodge_direction),NAUTILUS_ACTION_COMMIT);
        }
    }else if(incoming)report(*incoming,locomotion_.dodge(actor,incoming->kind,incoming->dodge_direction));
    // 缓存闪避优先于攻击缓冲，且在后半段等待自然完成，不被普通移动/格挡抢占。
    if(guarding&&abilities_.can_interrupt_for_guard(actor))abilities_.cancel_attack(actor);
    if(queries_.buffered_attack(actor)){
        if(guarding)abilities_.clear_attack_buffer(actor);
        else if(queries_.attack_remaining(actor)<=0)abilities_.consume_buffered_attack(actor);
    }
    // 本固定步有待处理动作时先不恢复体力，避免攻击开始帧既恢复又扣除。
    if((*actor.control).actions_.empty()&&queries_.attack_remaining(actor)<=0&&!queries_.buffered_attack(actor)&&!guarding&&queries_.dodge_elapsed(actor)<0&&
        !((*actor.control).walk_&&((*actor.control).flags_&NAUTILUS_INPUT_SPRINT))&&(*actor.combat).stamina_regen_delay_<=0){
        const auto player=ctx_.access_.facts(actor.id);
        if(player&&player->stamina<player->max_stamina)
            require(ctx_.access_.change_stamina(actor.id,static_cast<float>(ctx_.config_.stamina_regen_mps*dt)),"restore stamina");
    }
    while(!(*actor.control).actions_.empty()){
        const auto action=(*actor.control).actions_.front();(*actor.control).actions_.pop_front();
        if(const auto request=decode_ability_request(action)){report(action,request_ability(*request));continue;}
        ActionRequestResult result;
        switch(action.kind){
            case NAUTILUS_JUMP:result=locomotion_.jump(actor);break;
            case NAUTILUS_JUMP_PRESS:result=locomotion_.press_jump(actor);break;
            case actor_switch_command:
                if(ctx_.world_.partial_world&&!ctx_.access_.item_gear(actor.id,action.locked_id))
                    result=ActionRequestStatus::awaiting_authority;
                else result=equipment_.request_switch(actor,action.locked_id);
                break;
            case NAUTILUS_QUICKSLOT_1:case NAUTILUS_QUICKSLOT_2:case NAUTILUS_QUICKSLOT_3:case NAUTILUS_QUICKSLOT_4:
                result=select_quickslot(actor,action.kind-NAUTILUS_QUICKSLOT_1);break;
            default:
                if(actor.character||actor.player_controlled()||actor.ai_controlled()){
                    if(ctx_.effects_.world_command){ctx_.effects_.world_command(ctx_.effects_.user,action);result=true;}
                    else result=ActionRequestStatus::awaiting_authority;
                }
                break;
        }
        report(action,result);
    }
    abilities_.tick_attack_hold(actor,dt);
    locomotion_.tick_jump_charge(actor,dt);
    // 接敌途中手动移动会撤销整次攻击，包括已缓冲的连击。
    if(actor.control->walk_&&queries_.attack_remaining(actor)>0&&queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_MOVE)){
        if(actor.attack_motion.approaching()||(!queries_.buffered_attack(actor)&&!queries_.buffered_dodge(actor)))abilities_.cancel_attack(actor);
    }
}
}
