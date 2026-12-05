#include "nautilus/nautilus_game.hpp"
#include "nautilus/systems/combat_relations.hpp"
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
bool Game::weapon_geometry(uint32_t gear,nautilus_weapon_geometry& out)const{
    if(!gear||gear>inventory_system_.gear_count())return false;
    out={};
    const auto& profile=weapon_system_.profile(gear);
    const auto& geometry=combat_executor_.geometry();
    if(profile.attack){
        if(profile.attack->projectile){
            const auto* origin=geometry.projectile_origin(profile.attack->projectile->geometry);
            if(!origin)return false;
            out.projectile_origin=*origin;
        }else{
            const auto* blade=geometry.blade(inventory_system_.catalog().at(gear-1).blade);
            if(!blade)return false;
            out.blade_a=blade->local.a;out.blade_b=blade->local.b;out.blade_radius_m=blade->radius;
        }
    }
    if(profile.guard){
        const auto* box=geometry.shield(profile.guard->geometry);
        if(!box)return false;
        out.guard_center=box->center;out.guard_half=box->half;
        out.guard_socket=static_cast<uint32_t>(profile.guard->socket);
    }
    return true;
}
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
        out[i]={a.pose.p,a.pose.f,a.id,s.health,s.effective_attributes.max_health,s.effective_attributes.attack+weapon_system_.base_attack(action_system_.preferred_attack_gear(a)),a.kind,a.mode,0};
    }
}
static const char* enemy_state(const ActorRuntime& a,const ActionSystem& actions) noexcept{
    if(a.mode==NAUTILUS_REST)return "死亡";
    if(a.status.hit_stun>0)return "受击硬直";
    switch(a.mode){
        case NAUTILUS_RETURN:return "归巢";
        case NAUTILUS_WINDUP:return "冲撞前摇";
        case NAUTILUS_CHARGE:return "冲撞";
        case NAUTILUS_RECOVER:return "恢复";
        case NAUTILUS_STUNNED:return "眩晕";
    }
    if(a.pursuit.lost)return "搜索";
    if(a.pursuit.blocked_since)return "追击受阻";
    if(a.control)switch(actions.execution(a).phase){
        case AbilityPhase::prepare:return "准备";
        case AbilityPhase::windup:return "前摇";
        case AbilityPhase::active:return "攻击";
        case AbilityPhase::recovery:return "恢复";
        case AbilityPhase::sustained:return "持续动作";
        case AbilityPhase::interrupted:return "动作中断";
        default:break;
    }
    if(!a.target_id)return "巡逻 / 待机";
    return a.pursuit.retaliating?"反击 / 支援":"主动追击";
}
void Game::read_hurt_bodies(std::span<nautilus_hurt_body> out)const noexcept{
    const auto player=characters_.get_snapshot(player_actor().id);
    for(size_t i=0;i<actors_.size();++i){
        const auto& actor=actors_[i];
        const auto cap=combat_executor_.body_shape(actor);
        double alert=0;
        const auto stats=characters_.get_snapshot(actor.id);
        const bool enemy=!actor.player_id&&actor.kind!=NAUTILUS_RABBIT&&player&&stats&&
            hostile(stats.value.faction,player.value.faction);
        if(enemy&&stats.value.alive)
            alert=actor.control?npc_system_.combat_tactics().alert_range_m:config_.beast_alert_range_m;
        out[i]={actor.id,cap.axis.a,cap.axis.b,cap.radius,alert,enemy_view_angle_deg,
            actor.target_id,actor.last_enemy,enemy?enemy_state(actor,action_system_):"",actor.disengage_reason};
    }
}
uint32_t Game::combat_actor_count()const noexcept{
    return static_cast<uint32_t>(std::count_if(actors_.begin(),actors_.end(),[](const auto& a){return a.control&&a.combat;}));
}
void Game::read_combat_actors(std::span<nautilus_actor_combat_frame> out)const noexcept{
    size_t n=0;
    for(const auto& a:actors_)if(a.control&&a.combat){
        auto& row=out[n++];row={};const auto state=action_system_.attack_state(a);
        row.id=a.id;row.height_m=a.height_;row.stance=a.stance_;row.stage=state.stage;row.flags=(a.control->flags_&~uint32_t(NAUTILUS_INPUT_BOW_AIM))|(action_system_.aim_active(a)?uint32_t(NAUTILUS_INPUT_BOW_AIM):0u);
        row.dodge_phase=action_system_.dodge_elapsed(a)<0?-1.:std::clamp(action_system_.dodge_elapsed(a)/action_system_.dodge_duration(a),0.,1.);
        row.switch_phase=action_system_.switch_phase(a);
        row.elapsed_s=state.elapsed_s;row.duration_s=state.duration_s;row.windup_s=state.windup_s;row.active_s=state.active_s;
        row.charge=state.attack_charge_phase;row.prepare=state.attack_prepare_fraction;row.jump=state.jump_charge_phase;
        row.evade_direction=state.evade_direction;row.gear=state.gear;row.moving=a.control->walk_!=0||state.stage==NAUTILUS_ATTACK_APPROACH;
        for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)row.gears[i]=action_system_.worn(a,i);
        std::copy(std::begin(state.animation),std::end(state.animation),row.animation);
        if(state.stage||action_system_.aim_active(a))row.action_direction=a.combat->action_direction_;
        row.serial=state.serial;row.world_origin=add(combat_executor_.ground_position(a),scale(a.pose.p,a.height_));
        const auto& geometry=combat_executor_.geometry();
        const bool projectile=action_system_.has_projectile(state.gear);
        row.pose_phase=-1;row.guard_phase=0;
        if(state.stage==NAUTILUS_ATTACK_PREPARE||state.stage==NAUTILUS_ATTACK_CHARGE)
            row.pose_phase=projectile?state.attack_charge_phase:geometry.contact_phase(state.animation)*state.attack_prepare_fraction;
        else if(state.stage>=NAUTILUS_ATTACK_WINDUP&&state.stage<=NAUTILUS_ATTACK_RECOVERY)
            row.pose_phase=projectile?std::clamp((state.elapsed_s-state.windup_s)/std::max(.001,state.duration_s-state.windup_s),0.,1.):geometry.phase(state.animation,state.elapsed_s,state.windup_s,state.duration_s);
        const auto primary=action_system_.binding(a,InputChannel::primary),secondary=action_system_.binding(a,InputChannel::secondary);
        row.primary_gear=primary.gear;row.primary_binding=static_cast<uint32_t>(primary.kind);
        row.secondary_gear=secondary.gear;row.secondary_binding=static_cast<uint32_t>(secondary.kind);
        row.guard_gear=action_system_.guard_gear(a);
        if(const auto gear=row.guard_gear){
            const auto& capability=*weapon_system_.profile(gear).guard;
            if(const auto* profile=geometry.shield(capability.geometry))row.guard_phase=profile->phase;
            std::copy(capability.animation.begin(),capability.animation.end(),row.guard_animation);
        }
        for(const auto b:{primary,secondary})if(b.kind==BindingKind::aim){
            const auto& p=*weapon_system_.profile(b.gear).attack->projectile;
            std::copy(p.aim_animation.begin(),p.aim_animation.end(),row.aim_animation);break;
        }
        if(row.switch_phase>=0){
            const auto& animation=weapon_system_.profile(a.combat->switch_gear_).switch_animation;
            std::copy(animation.begin(),animation.end(),row.switch_animation);
        }
    }
}
nautilus_snapshot Game::snapshot_header() const {
    nautilus_snapshot out{};
    out.actor_count=static_cast<uint32_t>(actors_.size());out.equipment_mask=player_assets_.equipment_mask();
    out.rock=world_system_.rock();out.home=world_system_.home();out.radius=config_.radius;out.height=player_actor().height_;out.swing=combat_state().melee_step_m_>0||action_system_.preparing_attack(player_actor())?0.:action_system_.attack_remaining(player_actor());
    const auto* idle=action_system_.entry_attack(player_actor(),false,action_system_.preferred_attack_channel(player_actor()));
    out.swing_duration=action_system_.attack_remaining(player_actor())>0&&!action_system_.preparing_attack(player_actor())?combat_state().attack_windup_+combat_state().attack_recovery_:
        (idle?idle->windup_s+idle->active_s+idle->recovery_s:1.);
    out.dodge_phase=action_system_.dodge_elapsed(player_actor())<0?-1.:std::clamp(action_system_.dodge_elapsed(player_actor())/action_system_.dodge_duration(player_actor()),0.,1.);
    out.tick=tick_;out.friendship=world_system_.friendship();out.berries=player_assets_.berries();out.stance=player_actor().stance_;out.message=events_.message();out.bush_count=static_cast<uint32_t>(world_system_.bushes().size());
    return out;
}
uint32_t Game::read_impacts(std::span<nautilus_impact> out){return combat_system_.read_impacts(out);}
uint32_t Game::read_events(std::span<nautilus_event> out){
    return events_.read(out);
}
}
