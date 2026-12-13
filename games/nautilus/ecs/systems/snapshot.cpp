#include "nautilus/surface/motion_state.hpp"
#include "nautilus/surface/actor_snapshot.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/ecs/world/surface_scene.hpp"
#include "nautilus/rules/combat_relations.hpp"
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
bool SurfaceScene::weapon_geometry(uint32_t gear,nautilus_weapon_geometry& out)const{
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
SurfaceSnapshot SurfaceScene::snapshot() const {
    SurfaceSnapshot result{};
    static_cast<nautilus_snapshot&>(result)=snapshot_header();
    result.actors.resize(result.actor_count);
    read_actors(result.actors);
    return result;
}
void SurfaceScene::read_actors(std::span<nautilus_actor> out) const {
    const auto player=local_session_?player_actor().id:0;
    actors_.each_indexed<MotionState>([&](size_t i,const ActorRuntime& a,const MotionState& motion){
        const auto s=value(characters_.get_snapshot(a.id));
        out[i]={motion.pose.p,motion.pose.f,a.id,s.resources.at("health"),s.effective_attributes.at("max_health"),
            s.effective_attributes.at("attack")+weapon_system_.base_attack(action_system_.preferred_attack_gear(a)),
            a.profile.appearance,a.presentation_mode(),player&&can_attack_actor(player,a.id)};
    });
}
static const char* enemy_state(const ActorRuntime& a,const ActionSystem& actions) noexcept{
    if(a.behavior.mode==NAUTILUS_REST)return "死亡";
    if(a.reaction.effects.contains(timed::hit_stun))return "受击硬直";
    switch(a.presentation_mode()){
        case NAUTILUS_RETURN:return "归巢";
        case NAUTILUS_WINDUP:return "冲撞前摇";
        case NAUTILUS_CHARGE:return "冲撞";
        case NAUTILUS_RECOVER:return "恢复";
        case NAUTILUS_STUNNED:return "眩晕";
    }
    if(a.ai.pursuit.sight.lost_since())return "搜索";
    if(a.ai.pursuit.blocked_since)return "追击受阻";
    switch(actions.execution(a).phase){
        case AbilityPhase::prepare:return "准备";
        case AbilityPhase::windup:return "前摇";
        case AbilityPhase::active:return "攻击";
        case AbilityPhase::recovery:return "恢复";
        case AbilityPhase::sustained:return "持续动作";
        case AbilityPhase::interrupted:return "动作中断";
        default:break;
    }
    if(!a.ai.target_id)return "巡逻 / 待机";
    return a.ai.pursuit.retaliating?"反击 / 支援":"主动追击";
}
void SurfaceScene::read_hurt_bodies(std::span<nautilus_hurt_body> out)const noexcept{
    const auto player=characters_.get_snapshot(local_session_?player_actor().id:0);
    actors_.each_indexed([&](size_t i,const ActorRuntime& actor){
        const auto cap=combat_executor_.body_shape(actor);
        double alert=0;
        const auto stats=characters_.get_snapshot(actor.id);
        const bool enemy=actor.ai_controlled()&&actor.profile.combatant()&&player&&stats&&
            hostile(stats.value.faction,player.value.faction);
        if(enemy&&stats.value.alive)
            alert=actor.profile.behavior.algorithm==AIBehavior::tactical?npc_system_.combat_tactics().alert_range_m:actor.profile.behavior.alert_range_m;
        out[i]={actor.id,cap.axis.a,cap.axis.b,cap.radius,alert,enemy_view_angle_deg,
            actor.ai.target_id,actor.ai.last_enemy,enemy?enemy_state(actor,action_system_):"",actor.ai.disengage_reason};
    });
}
uint32_t SurfaceScene::combat_actor_count()const noexcept{
    uint32_t count=0;
    actors_.each<ActorInputState,AbilityRuntime>([&](const ActorRuntime&,const ActorInputState&,const AbilityRuntime&){++count;});
    return count;
}
void SurfaceScene::read_combat_actors(std::span<nautilus_actor_combat_frame> out)const noexcept{
    size_t n=0;
    actors_.each<ActorInputState,AbilityRuntime>([&](const ActorRuntime& a,const ActorInputState&,const AbilityRuntime&){
        out[n++]=sample_surface_actor_combat(a,action_system_,weapon_system_,combat_executor_.geometry(),
            add(combat_executor_.ground_position(a),scale(a.pose.p,surface_height(a))));
    });
}
nautilus_snapshot SurfaceScene::snapshot_header() const {
    nautilus_snapshot out{};
    out.actor_count=static_cast<uint32_t>(actors_.size());
    out.rock=world_system_.rock();out.home=world_system_.home();out.radius=config_.radius;
    out.tick=tick_;out.friendship=world_system_.friendship();out.message=events_.message();out.bush_count=static_cast<uint32_t>(world_system_.bushes().size());
    if(!local_session_)return out;
    const auto& player=player_actor();
    const auto remaining=action_system_.attack_remaining(player);
    const bool preparing=action_system_.preparing_attack(player);
    out.equipment_mask=inventory_system_.equipment_mask(player.id);
    out.height=surface_height(player);
    out.swing=player.attack_motion.approaching()||preparing?0.:remaining;
    const auto* idle=action_system_.entry_attack(player,false,action_system_.preferred_attack_channel(player));
    out.swing_duration=remaining>0&&!preparing?player.combat->attack_windup_+player.combat->attack_recovery_:
        (idle?idle->windup_s+idle->active_s+idle->recovery_s:1.);
    const auto dodge=action_system_.dodge_elapsed(player);
    out.dodge_phase=dodge<0?-1.:std::clamp(dodge/action_system_.dodge_duration(player),0.,1.);
    out.berries=inventory_system_.owned_count(player.id,config_.items.inventory.roles.berry);
    out.stance=player.action.stance_;
    return out;
}
uint32_t SurfaceScene::read_impacts(std::span<nautilus_impact> out){return combat_system_.read_impacts(out);}
uint32_t SurfaceScene::read_events(std::span<nautilus_event> out){
    return events_.read(out);
}
}
