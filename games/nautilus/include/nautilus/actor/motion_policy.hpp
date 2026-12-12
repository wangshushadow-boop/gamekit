#pragma once
#include "gamekit/movement/controller.hpp"

namespace nautilus {
using gamekit::movement::Vec3;
using gamekit::movement::Pose;
using gamekit::movement::add;
using gamekit::movement::scale;
using gamekit::movement::dot;
using gamekit::movement::ActorSpatialRules;
using gamekit::movement::SpatialRelation;
using gamekit::movement::SpatialFrame;
using gamekit::movement::MotionContact;
using gamekit::movement::MotionBodyState;
using gamekit::movement::MotionStep;
using gamekit::movement::MotionSource;
using gamekit::movement::MotionContribution;
using gamekit::movement::MotionFeedback;
using gamekit::movement::Impulse;
using gamekit::movement::Curve;
using gamekit::movement::action_direction;

// 接敌及攻击转向的运动状态。动作域仅发出取消请求、读取进度。
struct AttackMotionState {
    double remaining_m=0;
    Vec3 facing_from{},facing_to{};
    std::optional<Vec3> requested_facing;
    bool approaching()const noexcept{return remaining_m>0;}
    // 能力域提交接敌/转向请求；运动域独占预算的消费与实际朝向更新。
    void request(Vec3 from,Vec3 to,double distance,bool immediate=false) noexcept{
        facing_from=from;facing_to=to;remaining_m=distance;
        requested_facing=immediate?std::optional<Vec3>{to}:std::nullopt;
    }
    void cancel() noexcept{*this={};}
};
inline double jump_launch_speed(bool air,double charge,double minimum,double maximum) noexcept {
    return air?maximum:std::lerp(minimum,maximum,std::clamp(charge,0.,1.));
}
enum class JumpInput {press,release};
struct JumpMotionState {
    double jump_charge_s_=0;
    bool air_jump_ready_=false,air_jump_press_=false;
    // 准入由动作域给出；即便拒绝松键也必须清空蓄力，空中按键消费随后的松键。
    void command(MotionBodyState& body,JumpInput key,bool admitted,double hold_max,double minimum,double maximum) noexcept {
        const bool air=body.detached();
        admitted=admitted&&body.can_launch();
        if(key==JumpInput::press){
            const bool start=air&&air_jump_ready_&&admitted;
            air_jump_press_=air;
            if(start){
                air_jump_ready_=false;
                body.request_launch(jump_launch_speed(true,0.,minimum,maximum));
            }
        }else if(key==JumpInput::release){
            const double charge=hold_max>0?jump_charge_s_/hold_max:1.;
            jump_charge_s_=0;
            const bool start=admitted&&!air&&!air_jump_press_;
            air_jump_press_=false;
            if(start){
                air_jump_ready_=true;
                body.request_launch(jump_launch_speed(false,charge,minimum,maximum));
            }
        }
    }
    void tick(bool allowed,double dt,double maximum) noexcept {
        jump_charge_s_=allowed?std::min(maximum,jump_charge_s_+dt):0.;
    }
};
struct DodgeMotion {
    Curve command=Curve::none;
    double elapsed=0,duration=0,distance=0;
    Vec3 direction{};
    std::span<const double> curve{};
    bool active()const noexcept{return command!=Curve::none&&elapsed+1e-9<duration;}
    double advance(double dt) noexcept {
        const auto previous=elapsed;
        elapsed=std::min(duration,elapsed+dt);
        return distance*(gamekit::movement::curve_progress(command,elapsed,duration,curve)-gamekit::movement::curve_progress(command,previous,duration,curve));
    }
};
// 只读目标运动事实。世界查询不持有或推进动作时钟；未知目标与已失效目标分开处理。
struct MotionTarget {
    uint64_t id=0;
    Vec3 position{};
    SpatialFrame frame;
    bool attackable=false,visible=false;
    uint32_t kind=0;
};
struct MotionIntent {
    std::optional<Vec3> movement;
    Vec3 facing{};
    int walk=0,steer=0;
    double speed=0,scale=1,turn_speed=0,environment_scale=1;
    bool blocked=false;
};
// 能力到运动的只读值接口：无动作系统指针、装备定义或时间线写权限。
struct AttackMotionFacts {
    uint64_t target=0;
    double stop_m=0,max_approach_m=0,turn_speed=0,windup_s=0;
    bool active=false,preparing=false;
    double slow_range_m=.6,min_speed_scale=.35,arrival_margin_m=.01,turn_multiplier=3;
};
struct ActorMotionInput {
    MotionIntent intent;
    DodgeMotion dodge;
    AttackMotionFacts attack;
    MotionContribution action_motion;
    bool continuous=false,exclusive_action=false;
};

struct Steering {
    std::optional<Vec3> walk_forward_;
    Vec3 dodge_direction_{};
};
struct MotionState : MotionBodyState {
    JumpMotionState jump_motion;
    AttackMotionState attack_motion;
    MotionContribution autonomous_motion;
    MotionFeedback motion_feedback;
};
// 回调只在当前步内同步使用。提交者把碰撞后的真实位姿写回同一份状态。
struct MotionPort {
    void* user=nullptr;
    gamekit::movement::SpeedAdjustment adjust_speed=nullptr;
    bool (*submit)(void*,MotionBodyState&,const MotionStep&,double)=nullptr;
    SpatialFrame (*frame)(void*)=nullptr;
    std::optional<MotionTarget> (*target)(void*,uint64_t)=nullptr;
    bool partial_world=false,restore_idle_facing=false;
};
bool step_motion(MotionState&,ActorMotionInput,Impulse&,Steering*,const MotionPort&,const ActorSpatialRules&,double dt);
void prepare_facing(MotionState&,const AttackMotionFacts&,const MotionPort&,const ActorSpatialRules&,double dt);
void finish_facing(MotionState&,const AttackMotionFacts&,const MotionPort&,const ActorSpatialRules&,double previous,double elapsed);
}
