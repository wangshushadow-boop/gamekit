#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
PlayerActionPreview ActionSystem::player_preview(const ActorRuntime& actor) const {
    PlayerActionPreview result;
    const auto tags=queries_.actor_tags(actor);
    result.airborne=(tags&action_tags::airborne)!=0;
    if(!actor.control||!actor.combat||!(tags&action_tags::alive))return result;
    const auto add=[&](uint32_t command){result.commands.push_back({command,{},0.});};
    const auto clip=[&](uint32_t command,const AttackDefinition& def,const std::string& animation){
        result.commands.push_back({command,animation,def.windup_s+def.active_s+def.recovery_s});
    };
    if(can_crouch(actor))result.flags|=NAUTILUS_INPUT_CROUCH;
    if(can_sprint(actor,.02))result.flags|=NAUTILUS_INPUT_SPRINT;
    const bool sustain=abilities_.can_sustain(actor);
    for(auto channel:{InputChannel::primary,InputChannel::secondary}){
        const auto binding=queries_.binding(actor,channel);
        if(sustain&&binding.kind==BindingKind::guard&&abilities_.can_guard(actor))result.flags|=input_flag(channel);
        if(sustain&&abilities_.can_aim(actor,binding)&&!queries_.guard_requested(actor))result.flags|=NAUTILUS_INPUT_BOW_AIM;
        if(binding.kind!=BindingKind::attack)continue;
        if(abilities_.press_admission(actor,channel)==Admission::start){
            const auto& def=*queries_.entry_attack(actor,false,channel);
            const auto& profile=ctx_.weapon_system_.profile(binding.gear).attack;
            const bool projectile=queries_.has_projectile(binding.gear);
            result.commands.push_back({attack_press_command(channel),projectile?profile->projectile->prepare_animation:def.animation,
                projectile?queries_.projectile_draw(binding.gear):ctx_.config_.attack_charge_max_s});
        }
        for(bool heavy:{false,true}){
            const auto* def=queries_.entry_attack(actor,heavy,channel);
            if(def&&abilities_.attack_admission(actor,*def,channel)==Admission::start)
                clip(attack_command(channel,heavy),*def,def->animation);
        }
        if(actor.combat->attack_input_held_&&abilities_.can_release_prepare(actor,channel)&&
           actor.combat->melee_step_m_<=0&&abilities_.release_ready(actor)){
            // 正式出招在准备时间线结束后判定，用同一控制器的只读副本查询。
            auto after=actor.state;
            after.body().timeline.cancel();
            const auto* def=queries_.release_attack(actor,actor.combat->attack_hold_s_).definition;
            if(def&&abilities_.can_start_weapon(actor,*def,channel,true,after,queries_.actor_tags(actor,after)))
                clip(attack_release_command(channel),*def,def->animation);
        }
    }
    if(!queries_.buffered_dodge(actor)){
        for(uint32_t kind:{NAUTILUS_DODGE_FORWARD,NAUTILUS_STEP_EVADE}){
            const auto decision=locomotion_.dodge_admission(actor,kind);
            if(decision==Admission::start||decision==Admission::interrupt)add(kind);
        }
    }
    if(result.airborne?locomotion_.can_air_jump(actor):locomotion_.can_charge_jump(actor))add(NAUTILUS_JUMP_PRESS);
    // 释放空格的输入已清除 jump_held，快照仍可能保存按下时的标志。
    if(locomotion_.jump_admission(actor,tags&~action_tags::jump_held)!=Admission::reject)add(NAUTILUS_JUMP);
    if(equipment_.can_start_switch(actor))add(NAUTILUS_QUICKSLOT_1);
    return result;
}

void ActionSystem::clear_actor_actions(ActorRuntime& actor) {
    const bool innate=queries_.execution(actor).kind==AbilityKind::contact_charge;
    abilities_.cancel_attack(actor);abilities_.stop_sustained(actor);
    if(innate)actor.set_mode(NAUTILUS_IDLE);
    if(actor.control){actor.control->actions_.clear();actor.control->jump_charge_s_=0;actor.control->walk_forward_.reset();}
    actor.pending_item=0;
    actor.state.reset();
}

void ActionSystem::apply_guard_stun(ActorRuntime& actor,double duration) {
    if(queries_.actor_tags(actor)&nautilus::action_tags::super_armor)return;
    actor.status.guard_stun=std::max(0.,duration);
    if(actor.status.guard_stun>0&&ctx_.status_rules_.guard_stun_interrupts){
        // 普通格挡硬直取消攻击/换装，但不重新开启已消耗的完美格挡窗口。
        const auto guard=actor.combat?actor.combat->sustained:SustainedAbility{};
        clear_actor_actions(actor);
        if(actor.combat&&guard.kind==AbilityKind::guard){actor.combat->sustained=guard;actor.stance_=NAUTILUS_GUARD;}
    }
}

bool ActionSystem::request_ability(const AbilityRequest& request) {
    const auto source=ctx_.actors_.index_of(request.actor);
    if(!source)return false;
    auto& actor=ctx_.actors_[*source];
    if(!actor.present()||actor.mode==NAUTILUS_REST)return false;
    // 松键只消费本角色当前按住的通道；目标消失时也必须允许取消蓄力。
    if(request.intent==AbilityIntent::release)return actor.combat&&abilities_.attack_release(actor,request.channel);
    if(request.intent==AbilityIntent::cancel_prepare){
        if(!actor.combat)return false;
        if(queries_.preparing_attack(actor)||actor.combat->melee_step_m_>0){abilities_.cancel_attack(actor);return true;}
        if(actor.combat->attack_input_held_){abilities_.clear_attack_input(actor);return true;}
        return false; // 已提交的正式攻击只能走原有取消窗口
    }
    if(request.intent==AbilityIntent::gather){
        // 直接采集是原有世界交互能力，无武器要求；同样经过存活、落地、动作互斥门禁。
        if((request.resource_kind!=NAUTILUS_WOOD&&request.resource_kind!=NAUTILUS_STONE)||
            !actor.session||!actor.combat||queries_.attack_remaining(actor)>0||queries_.dodge_elapsed(actor)>=0||
            queries_.switching(actor)||!ctx_.action_policies_.attack.permits(queries_.actor_tags(actor)))return false;
        ctx_.effects_.execute(ctx_.effects_.user,{AbilityEffectKind::gather_resource,actor.id,0,0.,request.resource_kind});
        return true;
    }
    if(request.target&&request.target!=UINT64_MAX&&!queries_.can_attack(actor.id,request.target))return false;
    if(queries_.entry_attack(actor,request.intent==AbilityIntent::activate&&request.heavy,request.channel)){
        actor.enable_weapon_control();
        if(request.intent==AbilityIntent::press)return abilities_.attack_press(actor,request.target,request.channel);
        return abilities_.primary_action(actor,request.target,request.heavy,request.channel);
    }
    return request.intent==AbilityIntent::activate&&request.channel==InputChannel::primary&&!request.heavy&&
        !queries_.preferred_attack_gear(actor)&&abilities_.start_innate(request);
}

void ActionSystem::consume_guard(ActorRuntime& a,bool perfect,double impact_scale) {
    if(!queries_.guard_active(a))return;
    const auto& profile=*ctx_.weapon_system_.profile(a.combat->sustained.gear).guard;
    if(!ctx_.spend_stamina(a,perfect?profile.perfect_stamina:profile.stamina))return;
    if(perfect){
        a.combat->sustained.perfect_used=true;a.status.guard_stun=0;
        a.combat->counter_left_=ctx_.config_.perfect_counter_window_s;
    }else{
        apply_guard_stun(a,ctx_.config_.guard_stun_s*impact_scale);
        a.combat->counter_left_=ctx_.config_.counter_window_s;
    }
}

void ActionSystem::tick_actor_status(ActorRuntime& actor,double dt) noexcept {
    actor.status.tick_common(dt);actor.status.tick_hit_stun(dt);
    actor.status.poise_damage=std::max(0.,actor.status.poise_damage-ctx_.config_.poise_recovery_per_s*dt);
    if(actor.combat){auto& c=*actor.combat;c.counter_left_=std::max(0.,c.counter_left_-dt);c.stamina_regen_delay_=std::max(0.,c.stamina_regen_delay_-dt);}
}

void ActionSystem::pause(ActorRuntime& actor) {
    if(!actor.control||!actor.combat)return;
    auto& input=*actor.control;auto& combat=*actor.combat;
    actor.pending_item=0;if(queries_.switching(actor))actor.state.equipment().timeline.cancel();
    combat.aim_ray_.reset();input.actions_.clear();actor.state.body().buffer.clear();input.walk_=input.steer_=0;input.walk_forward_.reset();input.movement_.reset();
    if(queries_.dodge_elapsed(actor)>=0)actor.state.body().timeline.cancel();
    if(queries_.preparing_attack(actor)||combat.melee_step_m_>0)abilities_.cancel_attack(actor);else abilities_.clear_attack_input(actor);
    input.flags_=0;abilities_.stop_sustained(actor);input.jump_charge_s_=0;
    input.air_jump_press_=false;
    if(actor.stance_==NAUTILUS_DODGE||actor.stance_==NAUTILUS_STEP_DODGE||actor.stance_==NAUTILUS_GUARD)actor.stance_=NAUTILUS_WALK;
}

void ActionSystem::process_action_requests(ActorRuntime& actor, double dt) {
    if(!actor.control||!actor.combat||actor.mode==NAUTILUS_REST)return;
    if(queries_.dodge_elapsed(actor)>=0&&actor.state.body().timeline.complete())actor.state.body().timeline.finish();
    // 一次动作只保存一个后续闪避；已缓存时，本固定步新增的重复闪避全部丢弃。
    std::erase_if((*actor.control).actions_,[&](const ActorCommand& a){return a.actor_id!=actor.id;});
    const auto is_evade=[](const ActorCommand& a){return a.kind==NAUTILUS_DODGE_FORWARD||a.kind==NAUTILUS_STEP_EVADE;};
    const auto evade=std::find_if((*actor.control).actions_.begin(),(*actor.control).actions_.end(),is_evade);
    std::optional<ActorCommand> incoming;
    if(evade!=(*actor.control).actions_.end())incoming=*evade;
    std::erase_if((*actor.control).actions_,is_evade);
    const bool guarding=queries_.guard_requested(actor);
    if((guarding||((*actor.control).flags_&NAUTILUS_INPUT_CROUCH))&&queries_.buffered_dodge(actor))actor.state.body().buffer.clear();
    if(queries_.buffered_dodge(actor)){
        if(!actor.state.body().timeline.active()&&ctx_.action_policies_.evade.permits(queries_.actor_tags(actor))){
            const auto next=*actor.state.body().buffer.take();if(next.actor_id==actor.id)locomotion_.dodge(actor,next.kind,next.dodge_direction);
        }
    }else if(incoming)locomotion_.dodge(actor,incoming->kind,incoming->dodge_direction);
    // 缓存闪避优先于攻击缓冲，且在后半段等待自然完成，不被普通移动/格挡抢占。
    if(guarding&&queries_.attack_remaining(actor)>0&&!queries_.buffered_dodge(actor)&&
        actor.state.arbitrate(ctx_.action_policies_.guard,queries_.actor_tags(actor),true,queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_GUARD),false)==Admission::interrupt)abilities_.cancel_attack(actor);
    if(queries_.buffered_attack(actor)){
        if(guarding)abilities_.clear_attack_buffer(actor);
        else if(queries_.attack_remaining(actor)<=0)abilities_.consume_buffered_attack(actor);
    }
    // 本固定步有待处理动作时先不恢复体力，避免攻击开始帧既恢复又扣除。
    if((*actor.control).actions_.empty()&&queries_.attack_remaining(actor)<=0&&!queries_.buffered_attack(actor)&&!guarding&&queries_.dodge_elapsed(actor)<0&&
        !((*actor.control).walk_&&((*actor.control).flags_&NAUTILUS_INPUT_SPRINT))&&(*actor.combat).stamina_regen_delay_<=0){
        const auto player=value(ctx_.characters_.get_snapshot(actor.id));
        if(player.stamina<player.effective_attributes.max_stamina)
            value(ctx_.characters_.apply_stamina_delta(player.id,static_cast<float>(ctx_.config_.stamina_regen_mps*dt)));
    }
    while(!(*actor.control).actions_.empty()){
        const auto action=(*actor.control).actions_.front();(*actor.control).actions_.pop_front();
        if(const auto request=decode_ability_request(action)){request_ability(*request);continue;}
        switch(action.kind){
            case NAUTILUS_JUMP:locomotion_.jump(actor);break;
            case NAUTILUS_JUMP_PRESS:locomotion_.press_jump(actor);break;
            case actor_switch_command:equipment_.request_switch(actor,action.locked_id);break;
            default:if(actor.session)ctx_.effects_.world_command(ctx_.effects_.user,action);break;
        }
    }
    abilities_.tick_attack_hold(actor,dt);
    locomotion_.tick_jump_charge(actor,dt);
    // 接敌途中手动移动会撤销整次攻击，包括已缓冲的连击。
    if(actor.control->walk_&&queries_.attack_remaining(actor)>0&&queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_MOVE)){
        if(actor.combat->melee_step_m_>0||(!queries_.buffered_attack(actor)&&!queries_.buffered_dodge(actor)))abilities_.cancel_attack(actor);
    }
}
}
