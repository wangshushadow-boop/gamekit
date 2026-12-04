#include "nautilus/nautilus_game.hpp"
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
// 玩家、AI、击退与自动接敌统一经过此处；原有 Motion Provider 保持不变。
bool Game::execute_actor_motion(ActorRuntime& actor,const ActorCommand& command,double distance_m,bool avoid,bool slide) noexcept{
    if(command.actor_id!=actor.id||!actor.id||command.kind!=actor_move_command)return false;
    if(command.dodge_direction)actor.pose.f=*command.dodge_direction;
    const bool moved=move_pose(actor.pose,distance_m,avoid,slide);
    update_actor_spatial(actor);return moved;
}
// 运动与姿态更新；实际位移仍由原有 Motion Provider 执行。
double Game::update_player_movement(double dt){
    const auto& c=config_;auto& player=actors_[0];
    if(player_actor().vertical_speed_||player_actor().height_){
        const double gravity=c.gravity; // 起跳后不再根据按键改变重力或上升速度。
        if(vertical_motion_){
            double actual[2]{};
            require(vertical_motion_(motion_user_,player_actor().height_,player_actor().vertical_speed_,gravity,dt,actual)==0&&
                std::isfinite(actual[0])&&std::isfinite(actual[1])&&actual[0]>=0&&
                (actual[0]>0||actual[1]==0),"invalid motion feedback");
            player_actor().height_=actual[0];player_actor().vertical_speed_=actual[1];
        }else{
            player_actor().height_=std::max(0.,player_actor().height_+player_actor().vertical_speed_*dt-.5*gravity*dt*dt);
            player_actor().vertical_speed_=player_actor().height_>0?player_actor().vertical_speed_-gravity*dt:0;
        }
        if(player_actor().height_==0)player_state().air_jump_ready_=false;
    }
    double speed=value(characters_.get_snapshot(player.id)).effective_attributes.movement_speed_mps;
    player_actor().stance_=NAUTILUS_WALK;
    if(!player_actor().height_&&(player_state().flags_&NAUTILUS_INPUT_SECONDARY)&&!attack_remaining()&&action_policies_.guard.permits(action_tags())){player_actor().stance_=NAUTILUS_GUARD;speed=c.crouch_speed;}
    else if(!player_actor().height_&&(player_state().flags_&NAUTILUS_INPUT_CROUCH)){player_actor().stance_=NAUTILUS_CROUCH;speed=c.crouch_speed;}
    else if((player_state().flags_&NAUTILUS_INPUT_SPRINT)&&player_state().walk_>0&&action_policies_.sprint.permits(action_tags())&&
        spend_stamina(c.sprint_stamina_per_s*dt)){player_actor().stance_=NAUTILUS_SPRINT;speed=c.sprint_speed;}
    // 完美格挡计时从实际进入防御姿态开始，而不是从按键被阻塞时开始。
    if(player_actor().stance_==NAUTILUS_GUARD&&dodge_elapsed()<0){
        if(!combat_state().guard_held_){combat_state().guard_held_=true;combat_state().guard_age_=0;combat_state().perfect_guard_used_=false;}
        else combat_state().guard_age_+=dt;
    }else{combat_state().guard_held_=false;combat_state().guard_age_=0;combat_state().perfect_guard_used_=false;}
    // 水域可涉水通行，但速度减半；建筑和种植仍需陆地。
    const bool bow_aim=has_projectile(inventory_system_.worn(0))&&(player_state().flags_&NAUTILUS_INPUT_BOW_AIM);
    if(bow_aim)speed=c.crouch_speed;
    if(water_at(player.pose.p))speed*=.5;
    // 主动移动倍率由动作定义提供，自动接敌仍使用未缩放的移动速度。
    const auto* action=combat_state().attack_definition_;
    const double movement_scale=attack_remaining()>0&&combat_state().melee_step_m_<=0&&!bow_aim?(action?action->movement_scale:0.):1.;
    if(player_actor().status.staggered()){
        player_state().walk_forward_.reset();
    }else if(dodge_elapsed()>=0){
        player_state().walk_forward_.reset();
        const bool step_dodge=player_actor().state.body().timeline.id()==NAUTILUS_STEP_EVADE;
        player_actor().stance_=step_dodge?NAUTILUS_STEP_DODGE:NAUTILUS_DODGE;
        const double previous=player_actor().state.body().timeline.elapsed();
        player_actor().state.body().timeline.advance(dt);
        const double next=player_actor().state.body().timeline.elapsed();
        // 权威位移以米计算；两种闪避均保存原朝向，球面法向变化时平行传输。
        const double distance_m=step_dodge?c.step_dodge_distance_m:c.dodge_distance_m;
        const double delta=distance_m*(dodge_progress(next)-dodge_progress(previous));
        const auto before_pose=player.pose;
        execute_actor_motion(player,ActorCommand::move(player.id,toward(before_pose.p,player_state().dodge_direction_)),delta*(water_at(before_pose.p)?.5:1.),false);
        player_state().dodge_direction_=player.pose.f;
        player.pose.f=transport_tangent(before_pose.p,player.pose.p,before_pose.f);
    }else if(movement_scale<=0){
        // 挥击动画双脚着地，收招后恢复方向输入。
        player_state().walk_forward_.reset();
    }else if(player_state().movement_){
        if(player_state().walk_){
            execute_actor_motion(player,ActorCommand::move(player.id,toward(player.pose.p,*player_state().movement_)),speed*dt*movement_scale,false,true);
        }
        if(dot(player_state().facing_,player_state().facing_)>0)player.pose.f=toward(player.pose.p,player_state().facing_);
    }else if(player_state().walk_){
        // 持续行走时保留输入基准，避免每个固定步都在上一次斜向上再转 45 度。
        Pose movement{player.pose.p,player_state().walk_forward_.value_or(player.pose.f)};
        const double offset=player_state().walk_*player_state().steer_*std::numbers::pi/4;
        if(player_state().steer_)turn(movement,offset);
        const auto requested_facing=movement.f;
        execute_actor_motion(player,ActorCommand::move(player.id,movement.f),player_state().walk_*speed*dt*movement_scale,false,true);
        movement=player.pose;
        // 身体朝向保持输入意图的切向投影，不因侧滑实际速度而突然旋转。
        player.pose.f=toward(movement.p,requested_facing);
        movement.f=player.pose.f;
        if(player_state().steer_)turn(movement,-offset);
        player_state().walk_forward_=movement.f;
    }else{
        player_state().walk_forward_.reset();
        if(player_state().steer_)turn(player.pose,player_state().steer_*c.turn_speed*dt);
    }
    return speed;
}
}
