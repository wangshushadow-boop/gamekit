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
// 运动与姿态更新；实际位移仍由原有 Motion Provider 执行。
double Game::update_player_movement(double dt){
    const auto& c=config_;auto& player=actors_[0];
    if(vertical_speed_||height_){
        const double gravity=c.gravity; // 起跳后不再根据按键改变重力或上升速度。
        if(vertical_motion_){
            double actual[2]{};
            require(vertical_motion_(motion_user_,height_,vertical_speed_,gravity,dt,actual)==0&&
                std::isfinite(actual[0])&&std::isfinite(actual[1])&&actual[0]>=0&&
                (actual[0]>0||actual[1]==0),"invalid motion feedback");
            height_=actual[0];vertical_speed_=actual[1];
        }else{
            height_=std::max(0.,height_+vertical_speed_*dt-.5*gravity*dt*dt);
            vertical_speed_=height_>0?vertical_speed_-gravity*dt:0;
        }
        if(height_==0)air_jump_ready_=false;
    }
    double speed=value(characters_.get_snapshot(player.id)).effective_attributes.movement_speed_mps;
    stance_=NAUTILUS_WALK;
    if(!height_&&(flags_&NAUTILUS_INPUT_SECONDARY)&&!attack_remaining()){stance_=NAUTILUS_GUARD;speed=c.crouch_speed;}
    else if(!height_&&(flags_&NAUTILUS_INPUT_CROUCH)){stance_=NAUTILUS_CROUCH;speed=c.crouch_speed;}
    else if((flags_&NAUTILUS_INPUT_SPRINT)&&walk_>0&&!attack_remaining()&&dodge_elapsed()<0&&guard_stun_<=0&&
        spend_stamina(c.sprint_stamina_per_s*dt)){stance_=NAUTILUS_SPRINT;speed=c.sprint_speed;}
    // 完美格挡计时从实际进入防御姿态开始，而不是从按键被阻塞时开始。
    if(stance_==NAUTILUS_GUARD&&dodge_elapsed()<0){
        if(!guard_held_){guard_held_=true;guard_age_=0;perfect_guard_used_=false;}
        else guard_age_+=dt;
    }else{guard_held_=false;guard_age_=0;perfect_guard_used_=false;}
    // 水域可涉水通行，但速度减半；建筑和种植仍需陆地。
    const bool bow_aim=inventory_system_.worn(0)==NAUTILUS_GEAR_BOW+1&&(flags_&NAUTILUS_INPUT_BOW_AIM);
    if(bow_aim)speed=c.crouch_speed;
    if(water_at(player.pose.p))speed*=.5;
    if(guard_stun_>0){
        walk_forward_.reset();
    }else if(dodge_elapsed()>=0){
        walk_forward_.reset();
        const bool step_dodge=body_actions_.timeline.id()==NAUTILUS_STEP_EVADE;
        stance_=step_dodge?NAUTILUS_STEP_DODGE:NAUTILUS_DODGE;
        const double previous=body_actions_.timeline.elapsed();
        body_actions_.timeline.advance(dt);
        const double next=body_actions_.timeline.elapsed();
        // 权威位移以米计算；两种闪避均保存原朝向，球面法向变化时平行传输。
        const double distance_m=step_dodge?c.step_dodge_distance_m:c.dodge_distance_m;
        const double delta=distance_m*(dodge_progress(next)-dodge_progress(previous));
        const auto before_pose=player.pose;
        Pose travel{before_pose.p,toward(before_pose.p,dodge_direction_)};
        move_pose(travel,delta*(water_at(before_pose.p)?.5:1.),false);
        player.pose=travel;dodge_direction_=travel.f;
        player.pose.f=transport_tangent(before_pose.p,travel.p,before_pose.f);
    }else if(attack_remaining()>0&&melee_step_m_<=0&&!bow_aim){
        // 挥击动画双脚着地，收招后恢复方向输入。
        walk_forward_.reset();
    }else if(movement_){
        if(walk_){
            Pose travel{player.pose.p,toward(player.pose.p,*movement_)};
            move_pose(travel,speed*dt,false,true);
            player.pose=travel;
        }
        if(dot(facing_,facing_)>0)player.pose.f=toward(player.pose.p,facing_);
    }else if(walk_){
        // 持续行走时保留输入基准，避免每个固定步都在上一次斜向上再转 45 度。
        Pose movement{player.pose.p,walk_forward_.value_or(player.pose.f)};
        const double offset=walk_*steer_*std::numbers::pi/4;
        if(steer_)turn(movement,offset);
        const auto requested_facing=movement.f;
        move_pose(movement,walk_*speed*dt,false,true);
        player.pose=movement;
        // 身体朝向保持输入意图的切向投影，不因侧滑实际速度而突然旋转。
        player.pose.f=toward(movement.p,requested_facing);
        movement.f=player.pose.f;
        if(steer_)turn(movement,-offset);
        walk_forward_=movement.f;
    }else{
        walk_forward_.reset();
        if(steer_)turn(player.pose,steer_*c.turn_speed*dt);
    }
    return speed;
}
}
