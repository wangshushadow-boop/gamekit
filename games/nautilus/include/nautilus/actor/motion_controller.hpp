#pragma once
#include "nautilus/actor/action_motion.hpp"
#include "nautilus/actor/spatial_rules.hpp"
#include "nautilus/actor/state_tags.hpp"
#include <optional>

namespace nautilus {
// 权威 ActorRuntime 和预测器直接持有同一类型的运动状态；无引擎、无世界写入能力。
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
struct JumpMotionState {
    double jump_charge_s_=0;
    bool air_jump_ready_=false,air_jump_press_=false;
    void apply_jump_input(uint32_t command,bool air,bool started) noexcept {
        const auto tags=action_tags::apply_jump_input(action_tags::jump_input(air_jump_ready_,air_jump_press_),command,air,started);
        air_jump_ready_=(tags&action_tags::air_jump_ready)!=0;
        air_jump_press_=(tags&action_tags::air_jump_press)!=0;
    }
    // 准入由动作域给出；即便拒绝松键也必须清空蓄力，空中按键消费随后的松键。
    void command(MotionBodyState& body,uint32_t key,bool admitted,double hold_max,double minimum,double maximum) noexcept {
        const bool air=body.detached();
        admitted=admitted&&body.can_launch();
        if(key==NAUTILUS_JUMP_PRESS){
            const bool start=air&&air_jump_ready_&&admitted;
            apply_jump_input(key,air,start);
            if(start)body.request_launch(jump_launch_speed(true,0.,minimum,maximum));
        }else if(key==NAUTILUS_JUMP){
            const double charge=jump_charge_s_/hold_max;
            jump_charge_s_=0;
            const bool start=admitted&&!air&&!air_jump_press_;
            apply_jump_input(key,false,start);
            if(start)body.request_launch(jump_launch_speed(false,charge,minimum,maximum));
        }
    }
    void tick(bool allowed,double dt,double maximum) noexcept {
        jump_charge_s_=allowed?std::min(maximum,jump_charge_s_+dt):0.;
    }
};
struct DodgeMotion {
    uint32_t command=0;
    double elapsed=0,duration=0,distance=0;
    Vec3 direction{};
    std::span<const double> curve{};
    bool active()const noexcept{return command!=0&&elapsed+1e-9<duration;}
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
    uint32_t kind=NAUTILUS_PLAYER;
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
struct MotionPlan {
    MotionContribution forced,primary;
    Pose facing;
    std::optional<Vec3> walk_forward;
    bool waiting=false;
};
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
struct ActorRuntime;
struct StatusState;
struct ActorWorldQuery;
struct AbilityTick;
struct ActorMotionFacts {double walk_speed=0,environment_scale=1;};
struct ActorMotionPort {
    void* user=nullptr;
    ActorMotionFacts (*facts)(void*,const ActorRuntime&)=nullptr;
    double (*adjust_speed)(void*,Pose,double)=nullptr;
    bool (*submit)(void*,ActorRuntime&,const MotionStep&,double)=nullptr;
};
// 能力到运动的只读值接口：无动作系统指针、装备定义或时间线写权限。
struct AttackMotionFacts {
    uint64_t target=0;
    double stop_m=0,max_approach_m=0,turn_speed=0,windup_s=0;
    bool active=false,preparing=false;
};
struct ActorMotionInput {
    MotionIntent intent;
    DodgeMotion dodge;
    AttackMotionFacts attack;
    MotionContribution action_motion;
    bool continuous=false,exclusive_action=false;
};
// 共享意图仲裁；空间投影、距离、朝向与物理反馈由场景策略提供。
class MotionController {
public:
    static bool eligible(const ActorRuntime&) noexcept;
    static MotionContribution consume_force(StatusState&,Pose,double dt,const ActorSpatialRules&) noexcept;
    static bool step(ActorRuntime&,ActorMotionInput,const ActorMotionPort&,const ActorWorldQuery&,const ActorSpatialRules&);
    static void prepare_facing(ActorRuntime&,const AttackMotionFacts&,const ActorWorldQuery&,const ActorSpatialRules&,bool approaching);
    static void finish_facing(ActorRuntime&,const AttackMotionFacts&,const ActorWorldQuery&,const ActorSpatialRules&,const AbilityTick&,bool approaching);
};
}
