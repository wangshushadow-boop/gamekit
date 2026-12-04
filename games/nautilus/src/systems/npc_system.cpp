#include "nautilus/systems/npc_system.hpp"
#include "nautilus/controllers/ai_controller.hpp"
#include "gamekit/ai/template_loader.hpp"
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
namespace ai=gamekit::ai;
void NpcSystem::load_rules(const std::filesystem::path& root){
    forage_rule_=value(ai::load_template(root/"templates/ai/forage.yaml")).rule;
    follow_rule_=value(ai::load_template(root/"templates/ai/follow.yaml")).rule;
}
ai::TargetResult NpcSystem::select_food(std::span<const ai::Candidate> candidates) const{
    ai::TargetResult result{};
    require(ai::select_target(forage_rule_,candidates,result)==AI_OK,"AI forage");
    return result;
}
ai::TargetResult NpcSystem::select_friend(const ai::Candidate& candidate) const{
    ai::TargetResult result{};
    require(ai::select_target(follow_rule_,std::span<const ai::Candidate>(&candidate,1),result)==AI_OK,"AI follow");
    return result;
}
uint32_t NpcSystem::choose_rabbit_action(bool food_available,bool follow_available) const{
    // 保持现有行为优先级：跟随 > 觅食 > 待机。
    const std::array<ai::ActionOption,3> options{{{0,1,0,0},{1,food_available?1u:0u,1,0},{2,follow_available?1u:0u,2,0}}};
    uint32_t action=0;
    require(ai::choose_action(options,action)==AI_OK,"AI choose rabbit action");
    return action;
}
// AI 负责选择行为，执行层推进 ActorRuntime 的共享动作时间线与运动。
void NpcSystem::prepare(const ActorCommand& command,const NpcEffects& effects){
    // 只提交攻击意图；动作系统统一选择武器能力或自身能力。
    if(effects.request_attack)effects.request_attack(effects.user,command);
}
bool NpcSystem::update_beast_pursuit(NpcStep& step,size_t index,double dt){
    auto& beast=step.actors[index];
    const auto& c=step.config;
    if(beast.mode==NAUTILUS_RETURN){
        beast.ai_perceived=false;
        const double home_distance=step.spatial.distance(beast.pose.p,beast.nest.p);
        if(home_distance<=.3){
            beast.set_mode(NAUTILUS_IDLE);
        }else{
            beast.pose.f=toward(beast.pose.p,beast.nest.p);
            step.movement.execute(beast,AIController::move(beast.id),std::min(home_distance,dt*c.beast_chase_speed_mps),true);
        }
        return true;
    }
    if(beast.mode!=NAUTILUS_IDLE&&beast.mode!=NAUTILUS_CHASE){beast.ai_perceived=false;return false;}

    const auto target=step.actors.index_of(beast.target_id);
    const auto& enemy=target?step.actors[*target]:step.actors.player();
    const auto player=enemy.pose.p;
    const double gap=step.spatial.distance(beast.pose.p,player);
    if(beast.mode==NAUTILUS_IDLE&&gap>c.beast_alert_range_m){beast.ai_perceived=false;return false;}
    if(step.effects.can_attack&&!step.effects.can_attack(step.effects.user,beast.id,enemy.id)){
        if(beast.mode==NAUTILUS_CHASE){beast.set_mode(NAUTILUS_RETURN);return true;}
        return false;
    }
    // 进入攻击距离、首次发现或目标实例变化立即确认视线；追击距离与脱战每步判断。
    if(beast.mode==NAUTILUS_CHASE||!beast.ai_perceived||beast.ai_observed_player!=enemy.id||gap<=c.beast_charge_start_m||due(step,beast,true)){
        step.profiler.perception();beast.last_perception_tick=step.tick;beast.ai_player_visible=step.spatial.visible(beast.pose.p,player);
        beast.ai_perceived=true;beast.ai_observed_player=enemy.id;
    }
    if(step.spatial.distance(beast.nest.p,player)>c.beast_leash_m||
       step.spatial.distance(beast.nest.p,beast.pose.p)>c.beast_leash_m||!beast.ai_player_visible){
        if(beast.mode==NAUTILUS_IDLE)return false;
        beast.set_mode(NAUTILUS_RETURN);
    }else if(gap<=c.beast_charge_start_m){
        step.profiler.decision();prepare(AIController::attack(beast.id,enemy.id),step.effects);
    }else{
        if(beast.mode!=NAUTILUS_CHASE){step.profiler.decision();beast.set_mode(NAUTILUS_CHASE);beast.target_id=enemy.id;}
        beast.pose.f=toward(beast.pose.p,player);
        if(!step.movement.execute(beast,AIController::move(beast.id),std::min(dt*c.beast_chase_speed_mps,gap),true))
            beast.set_mode(NAUTILUS_RETURN);
    }
    return true;
}

void NpcSystem::update_animal(NpcStep& step,size_t index,double dt){
    auto& a=step.actors[index];const auto& c=step.config;
    a.status.tick_common(dt);
    a.status.poise_damage=std::max(0.,a.status.poise_damage-c.poise_recovery_per_s*dt);
    if(a.status.hit_stun>1e-9&&a.mode!=NAUTILUS_REST){
        // 受力方向保持在球面切平面；每步由已注册的 Motion Provider 执行碰撞。
        if(a.status.push_remaining_s>1e-9&&a.status.push_remaining_m>1e-9){
            const double slice=std::min(dt,a.status.push_remaining_s);
            const double displacement=a.status.push_remaining_m*slice/a.status.push_remaining_s;
            const auto facing=a.pose.f;
            step.movement.execute(a,AIController::move(a.id,toward(a.pose.p,a.status.push_direction)),displacement,false);
            a.status.push_direction=a.pose.f;a.pose.f=toward(a.pose.p,facing);
            a.status.push_remaining_m=std::max(0.,a.status.push_remaining_m-displacement);
            a.status.push_remaining_s=std::max(0.,a.status.push_remaining_s-slice);
        }
        a.status.tick_hit_stun(dt);
        if(step.status_rules.hit_stun_pauses)return; // 默认不推进原 AI 前摇、冲撞或逃跑计时
    }
    if(step.effects.update_weapon&&step.effects.update_weapon(step.effects.user,a,dt))return;
    // 武装 NPC 的非战斗选敌属于 AI，而非战斗执行器。靠近目标时提交同一 ActorCommand。
    const double weapon_range=step.effects.weapon_range?step.effects.weapon_range(step.effects.user,a):0.;
    if(weapon_range>0&&a.mode!=NAUTILUS_REST&&!a.state.body().timeline.active()){
        ActorId target=0;double nearest=weapon_range;
        if(!a.ai_goal_valid||due(step,a,false)){
            step.profiler.decision();a.last_decision_tick=step.tick;a.ai_goal_valid=true;
            for(auto i:step.spatial.actors_near(a.pose.p,nearest,step.actors.size())){
                const auto& b=step.actors[i];const auto d=step.spatial.distance(a.pose.p,b.pose.p);
                if(d<=nearest&&step.effects.can_attack&&step.effects.can_attack(step.effects.user,a.id,b.id)&&step.spatial.visible(a.pose.p,b.pose.p)){nearest=d;target=b.id;}
            }
            a.target_id=target;
        }
        if(const auto selected=step.actors.index_of(a.target_id);selected&&step.effects.can_attack&&step.effects.can_attack(step.effects.user,a.id,a.target_id)){
            const auto& b=step.actors[*selected];const auto gap=step.spatial.distance(a.pose.p,b.pose.p);
            if(gap<=weapon_range&&step.spatial.visible(a.pose.p,b.pose.p)){
                if(gap>.001)a.pose.f=toward(a.pose.p,b.pose.p);
                prepare(AIController::attack(a.id,b.id),step.effects);
            }
        }
        return;
    }
    a.advance_mode(dt);
    double idle_dt=dt;
    if(a.simulation_lod==2&&a.mode==NAUTILUS_IDLE){
        const auto& lod=step.significance.config();
        ++a.idle_steps;
        const bool overdue=a.idle_steps>=lod.max_defer_steps;
        if(!overdue&&!step.scheduler.due(step.tick,a.id,lod.far_motion_hz))return;
        if(!budget_.admit(overdue)){++far_deferred_;return;}
        ++far_updates_;idle_dt=dt*a.idle_steps;a.idle_steps=0;
    }else a.idle_steps=0;
    if(step.abilities.resolve(a.kind,0,false).innate&&update_beast_pursuit(step,index,dt))return;
    if(a.mode==NAUTILUS_IDLE){
        const auto angle_to=[&](Vec3 p){
            return static_cast<float>(step.spatial.distance(a.pose.p,p)<.001?0:angular(a.pose.f,toward(a.pose.p,p))*180/std::numbers::pi);
        };
        const auto perceive=[&](Vec3 p,double range){
            if(step.spatial.distance(a.pose.p,p)>range)return 0u;
            uint32_t flags=step.spatial.visible(a.pose.p,p)?AI_VISIBLE:0u;
            if((flags&AI_VISIBLE)&&step.spatial.can_approach(a.pose.p,p))flags|=AI_REACHABLE;
            return flags;
        };
        auto goal=index<4?step.actors[2].nest.p:a.nest.p; // 新增原住生物在各自出生区活动
        if(a.kind==NAUTILUS_RABBIT){
            // 感知与决策分别错峰；缓存仅引用稳定果丛下标及角色实例 ID。
            const bool invalid_food=a.ai_food&&(*a.ai_food>=step.bushes.size()||step.bushes[*a.ai_food].ready>0);
            const bool invalid_follow=a.ai_follow&&a.ai_follow!=step.actors[0].id;
            const bool fresh=!a.ai_goal_valid||invalid_food||invalid_follow;
            if(fresh||due(step,a,true)){
                step.profiler.perception();a.last_perception_tick=step.tick;
                std::vector<ai::Candidate> candidates;
                const auto ids=step.spatial.bushes_near(a.pose.p,forage_radius(),step.bushes.size());
                candidates.reserve(ids.size());
                for(auto k:ids){
                    const auto& bush=step.bushes[k];
                    if(bush.ready>0||(index!=1&&step.spatial.distance(a.nest.p,bush.p)>=12))continue;
                    candidates.push_back({uint64_t(k+1),static_cast<float>(step.spatial.distance(a.pose.p,bush.p)),angle_to(bush.p),0,0,perceive(bush.p,forage_radius()),0});
                }
                const auto food=select_food(candidates);
                a.ai_food=food.id?std::optional<size_t>(size_t(food.id-1)):std::nullopt;
                const ai::Candidate friend_candidate{step.actors[0].id,static_cast<float>(step.spatial.distance(a.pose.p,step.actors[0].pose.p)),angle_to(step.actors[0].pose.p),0,0,
                    index==1&&step.friendship?(perceive(step.actors[0].pose.p,follow_radius())|AI_ALIVE):0u,0};
                const auto follow=select_friend(friend_candidate);
                a.ai_follow=follow.id;
            }
            if(fresh||due(step,a,false)){
                step.profiler.decision();a.last_decision_tick=step.tick;
                a.ai_action=choose_rabbit_action(a.ai_food.has_value(),a.ai_follow!=0);
                a.ai_goal_valid=true;
            }
            if(a.ai_action==1&&a.ai_food)goal=step.bushes[*a.ai_food].p;
            else if(a.ai_action==2&&a.ai_follow==step.actors[0].id)goal=step.actors[0].pose.p;
        }
        // 夜晚或恶劣天气回巢休息，战斗中的动物不强制打断。
        const bool night=step.environment.state.day_fraction<.22||step.environment.state.day_fraction>.78||step.environment.animals_hide;
        if(night)goal=a.nest.p;
        if(step.spatial.distance(a.pose.p,goal)>1){
            a.pose.f=toward(a.pose.p,goal);
            step.movement.execute(a,AIController::move(a.id),idle_dt*value(step.characters.get_snapshot(a.id)).effective_attributes.movement_speed_mps,true);
        }
        return;
    }
    if(step.effects.advance_innate&&step.effects.advance_innate(step.effects.user,a,dt))return;
    if(a.mode==NAUTILUS_FLEE)step.movement.execute(a,AIController::move(a.id),dt*3,true);
    if(!a.mode_remaining()){if(a.mode==NAUTILUS_REST)step.effects.respawn(step.effects.user,index);else a.set_mode(NAUTILUS_IDLE);}
}
}
