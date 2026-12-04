#include "nautilus/nautilus_game.hpp"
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
// NPC 行为更新保留现有策略；共享 Actor Runtime 留待 P2。
void Game::prepare(size_t beast,size_t target){
    // 主动攻击和受击反击共用同一前摇，目标只能是玩家。
    if(beast==0||target!=0||actors_[beast].kind!=NAUTILUS_BEAST)return;
    auto& a=actors_[beast];const auto& b=actors_[target];
    if(distance(a.pose.p,b.pose.p)>.001)a.pose.f=toward(a.pose.p,b.pose.p);
    a.target=target;a.mode=NAUTILUS_WINDUP;a.timer=config_.windup;
    say(NAUTILUS_BEAST_WINDUP);
}
bool Game::update_beast_pursuit(size_t index,double dt){
    auto& beast=actors_[index];
    const auto& c=config_;
    if(beast.mode==NAUTILUS_RETURN){
        const double home_distance=distance(beast.pose.p,beast.nest.p);
        if(home_distance<=.3){
            beast.mode=NAUTILUS_IDLE;
        }else{
            beast.pose.f=toward(beast.pose.p,beast.nest.p);
            move_pose(beast.pose,std::min(home_distance,dt*c.beast_chase_speed_mps),true);
        }
        return true;
    }
    if(beast.mode!=NAUTILUS_IDLE&&beast.mode!=NAUTILUS_CHASE)return false;

    const auto player=actors_[0].pose.p;
    const double gap=distance(beast.pose.p,player);
    if(beast.mode==NAUTILUS_IDLE&&gap>c.beast_alert_range_m)return false;
    if(distance(beast.nest.p,player)>c.beast_leash_m||
       distance(beast.nest.p,beast.pose.p)>c.beast_leash_m||!visible(beast.pose.p,player)){
        if(beast.mode==NAUTILUS_IDLE)return false;
        beast.mode=NAUTILUS_RETURN;
    }else if(gap<=c.beast_charge_start_m){
        prepare(index,0);
    }else{
        beast.mode=NAUTILUS_CHASE;
        beast.pose.f=toward(beast.pose.p,player);
        if(!move_pose(beast.pose,std::min(dt*c.beast_chase_speed_mps,gap),true))
            beast.mode=NAUTILUS_RETURN;
    }
    return true;
}

void Game::update_animal(size_t index,double dt){
    auto& a=actors_[index];const auto& c=config_;
    a.hit_stun_cooldown=std::max(0.,a.hit_stun_cooldown-dt);
    a.poise_damage=std::max(0.,a.poise_damage-c.poise_recovery_per_s*dt);
    if(a.hit_stun>1e-9&&a.mode!=NAUTILUS_REST){
        // 受力方向保持在球面切平面；每步由已注册的 Motion Provider 执行碰撞。
        if(a.push_remaining_s>1e-9&&a.push_remaining_m>1e-9){
            const double slice=std::min(dt,a.push_remaining_s);
            const double step=a.push_remaining_m*slice/a.push_remaining_s;
            const auto facing=a.pose.f;
            Pose push{a.pose.p,toward(a.pose.p,a.push_direction)};
            move_pose(push,step,false);
            a.pose.p=push.p;a.pose.f=toward(push.p,facing);
            a.push_direction=push.f;
            a.push_remaining_m=std::max(0.,a.push_remaining_m-step);
            a.push_remaining_s=std::max(0.,a.push_remaining_s-slice);
        }
        a.hit_stun=std::max(0.,a.hit_stun-dt);
        return; // 不推进原 AI 前摇、冲撞或逃跑计时
    }
    a.timer=std::max(0.,a.timer-dt);
    if(a.kind==NAUTILUS_BEAST&&update_beast_pursuit(index,dt))return;
    if(a.mode==NAUTILUS_IDLE){
        const auto angle_to=[&](Vec3 p){
            return static_cast<float>(distance(a.pose.p,p)<.001?0:angular(a.pose.f,toward(a.pose.p,p))*180/std::numbers::pi);
        };
        const auto perceive=[&](Vec3 p,double range){
            if(distance(a.pose.p,p)>range)return 0u;
            uint32_t flags=visible(a.pose.p,p)?AI_VISIBLE:0u;
            if((flags&AI_VISIBLE)&&can_approach(a.pose.p,p))flags|=AI_REACHABLE;
            return flags;
        };
        auto goal=index<4?actors_[2].nest.p:a.nest.p; // 新增原住生物在各自出生区活动
        if(a.kind==NAUTILUS_RABBIT){
            // 业务提供球面距离及可用性；通用 AI 只负责筛选和评分。
            goal=a.nest.p;
            std::vector<ai::Candidate> candidates;
            candidates.reserve(bushes_.size());
            for(size_t k=0;k<bushes_.size();++k){
                const auto& bush=bushes_[k];
                candidates.push_back({uint64_t(k+1),static_cast<float>(distance(a.pose.p,bush.p)),angle_to(bush.p),0,0,
                    bush.ready==0&&(index==1||distance(a.nest.p,bush.p)<12)?perceive(bush.p,npc_system_.forage_radius()):0u,0});
            }
            const auto food=npc_system_.select_food(candidates);
            const auto player_distance=distance(a.pose.p,actors_[0].pose.p);
            const ai::Candidate friend_candidate{actors_[0].id,static_cast<float>(player_distance),angle_to(actors_[0].pose.p),0,0,
                index==1&&friendship_?(perceive(actors_[0].pose.p,npc_system_.follow_radius())|AI_ALIVE):0u,0};
            const auto follow=npc_system_.select_friend(friend_candidate);
            const auto action=npc_system_.choose_rabbit_action(food.id!=0,follow.id!=0);
            if(action==1)goal=bushes_[food.index].p;
            else if(action==2)goal=actors_[0].pose.p;
        }
        // 夜晚或恶劣天气回巢休息，战斗中的动物不强制打断。
        const bool night=environment_.state.day_fraction<.22||environment_.state.day_fraction>.78||environment_.animals_hide;
        if(night)goal=a.nest.p;
        if(distance(a.pose.p,goal)>1){
            a.pose.f=toward(a.pose.p,goal);
            move_pose(a.pose,dt*value(characters_.get_snapshot(a.id)).effective_attributes.movement_speed_mps,true);
        }
        return;
    }
    // 防御性校验：任何非玩家目标都不能触发野怪冲撞。
    if((a.mode==NAUTILUS_WINDUP||a.mode==NAUTILUS_CHARGE)&&a.target!=0){
        a.mode=NAUTILUS_IDLE;a.timer=0;return;
    }
    if(a.mode==NAUTILUS_WINDUP&&!a.timer){a.mode=NAUTILUS_CHARGE;a.timer=.8;}
    if(a.mode==NAUTILUS_CHARGE){
        if(actors_[a.target].mode!=NAUTILUS_REST&&distance(a.pose.p,actors_[a.target].pose.p)<1.35&&hit(index,a.target)){
            // 完美格挡已经将攻击者设为眩晕，不得被普通收招覆盖。
            if(a.mode==NAUTILUS_CHARGE){a.mode=NAUTILUS_RECOVER;a.timer=1;}return;
        }
        if(!move_pose(a.pose,dt*c.charge_speed,false)){a.mode=NAUTILUS_STUNNED;a.timer=2;return;}
    }
    // 冲空也保留收招窗口，收招或眩晕结束后重新检查玩家位置和活动范围。
    if(a.mode==NAUTILUS_CHARGE&&!a.timer){a.mode=NAUTILUS_RECOVER;a.timer=1;return;}
    if((a.mode==NAUTILUS_RECOVER||a.mode==NAUTILUS_STUNNED)&&!a.timer){a.mode=NAUTILUS_CHASE;return;}
    if(a.mode==NAUTILUS_FLEE)move_pose(a.pose,dt*3,true);
    if(!a.timer){if(a.mode==NAUTILUS_REST)respawn(index);a.mode=NAUTILUS_IDLE;}
}
}
