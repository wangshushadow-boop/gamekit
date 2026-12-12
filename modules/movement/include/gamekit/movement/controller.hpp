#pragma once
#include "gamekit/movement/space.hpp"
#include <cstdint>
#include <optional>
#include <span>

namespace gamekit::movement {
using math::dot;
using math::scale;
using math::add;

// 无碰撞时按恒定加速度求位移；碰撞求解器使用末速度进行扫掠。
struct VerticalStep {double height,speed;};
inline VerticalStep vertical_step(double height,double speed,double gravity,double dt) noexcept {
    return {height+speed*dt-.5*gravity*dt*dt,speed-gravity*dt};
}
inline Vec3 translate(Vec3 position,Vec3 velocity,double dt) noexcept {
    return add(position,scale(velocity,dt));
}
enum class MotionContact : uint8_t { unconstrained, supported, detached };
// 场景决定局部物理参考系。无接触场景不提供支撑或起跳轴。
struct MotionSupport {
    MotionContact contact=MotionContact::unconstrained;
    Vec3 anchor_m{},launch_axis{};
};
struct MotionBodyState {
    Pose pose;
    // 位移、速度均为场景局部物理参考系中的三维量，不解释为地表高度。
    Vec3 frame_offset_m{},frame_velocity_mps{};
    MotionSupport support;
    std::optional<Vec3> requested_launch_velocity;
    bool detached()const noexcept{return support.contact==MotionContact::detached||requested_launch_velocity.has_value();}
    bool supported()const noexcept{return support.contact==MotionContact::supported&&!requested_launch_velocity;}
    bool can_launch()const noexcept{return dot(support.launch_axis,support.launch_axis)>1e-12;}
    void request_launch(double speed)noexcept{
        if(can_launch())requested_launch_velocity=scale(support.launch_axis,speed);
    }
};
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
enum class Curve {none,smooth,sampled};
inline double dodge_progress(Curve command,double elapsed,double duration,std::span<const double> curve) noexcept {
    if(!(duration>0)||!std::isfinite(elapsed)||command==Curve::none)return 0;
    const double t=std::clamp(elapsed/duration,0.,1.);
    if(command==Curve::smooth)return t*t*(3-2*t);
    if(curve.empty())return 0;
    const double x=t*(curve.size()-1);
    const auto i=static_cast<std::size_t>(x);
    return i+1==curve.size()?curve.back():std::lerp(curve[i],curve[i+1],x-i);
}

struct DodgeMotion {
    Curve command=Curve::none;
    double elapsed=0,duration=0,distance=0;
    Vec3 direction{};
    std::span<const double> curve{};
    bool active()const noexcept{return command!=Curve::none&&elapsed+1e-9<duration;}
    double advance(double dt) noexcept {
        const auto previous=elapsed;
        elapsed=std::min(duration,elapsed+dt);
        return distance*(dodge_progress(command,elapsed,duration,curve)-dodge_progress(command,previous,duration,curve));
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
// 运动来源的优先级由唯一仲裁器定义；强制位移独立合成，禁止隐式覆盖普通输入。
enum class MotionSource : uint8_t { none, locomotion, approach, action, forced };
struct MotionContribution {
    MotionSource source=MotionSource::none;
    Vec3 direction{};
    double distance_m=0,seconds=0,limit_m=0;
    bool slide=false,avoid=false;
    bool active()const noexcept{return source!=MotionSource::none&&std::abs(distance_m)>1e-12&&seconds>0;}
};
// 物理输入为米制位移；场景后端负责实际运动与碰撞。
struct MotionStep {Vec3 delta{};bool slide=false,avoid=false,keep_facing=true;std::optional<Vec3> launch_velocity;};
struct MotionFeedback {MotionSource source=MotionSource::none;bool moved=false;};
inline Vec3 action_direction(Vec3 origin,std::optional<Vec3> target)noexcept{
    if(!target)return {};
    const Vec3 d{target->x-origin.x,target->y-origin.y,target->z-origin.z};
    const double length=std::sqrt(dot(d,d));
    return length>1e-8?scale(d,1/length):Vec3{};
}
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

struct Impulse {
    double push_remaining_m=0,push_remaining_s=0;
    Vec3 push_direction{};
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
    double (*adjust_speed)(void*,Pose,double)=nullptr;
    bool (*submit)(void*,MotionBodyState&,const MotionStep&,double)=nullptr;
    SpatialFrame (*frame)(void*)=nullptr;
    std::optional<MotionTarget> (*target)(void*,uint64_t)=nullptr;
    bool partial_world=false,restore_idle_facing=false;
};
bool step(MotionState&,ActorMotionInput,Impulse&,Steering*,const MotionPort&,const ActorSpatialRules&,double dt);
void prepare_facing(MotionState&,const AttackMotionFacts&,const MotionPort&,const ActorSpatialRules&,double dt);
void finish_facing(MotionState&,const AttackMotionFacts&,const MotionPort&,const ActorSpatialRules&,double previous,double elapsed);
}
