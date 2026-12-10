#pragma once
#include "nautilus/actor/action_motion.hpp"
#include "nautilus/actor/state_tags.hpp"
#include <optional>

namespace nautilus {
// 权威 ActorRuntime 和预测器直接持有同一类型的运动状态；无引擎、无世界写入能力。
struct MotionBodyState {
    Pose pose;
    double height_=0,vertical_speed_=0,support_offset_m=0;
    bool airborne()const noexcept{return height_>0||vertical_speed_!=0;}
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
        const bool air=body.airborne();
        if(key==NAUTILUS_JUMP_PRESS){
            const bool start=air&&air_jump_ready_&&admitted;
            apply_jump_input(key,air,start);
            if(start)body.vertical_speed_=jump_launch_speed(true,0.,minimum,maximum);
        }else if(key==NAUTILUS_JUMP){
            const double charge=jump_charge_s_/hold_max;
            jump_charge_s_=0;
            const bool start=admitted&&!air&&!air_jump_press_;
            apply_jump_input(key,false,start);
            if(start)body.vertical_speed_=jump_launch_speed(false,charge,minimum,maximum);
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
inline Vec3 dodge_direction(Pose pose,std::optional<Vec3> direction) noexcept {
    return toward(pose.p,direction?(dot(*direction,*direction)>0?*direction:scale(pose.f,-1)):pose.f);
}
// 只读目标运动事实。世界查询不持有或推进动作时钟；未知目标与已失效目标分开处理。
struct MotionTarget {
    uint64_t id=0;
    Vec3 up{};
    double foot_radius=0;
    bool attackable=false,visible=false;
    uint32_t kind=NAUTILUS_PLAYER;
};
// 运动来源的优先级由唯一仲裁器定义；强制位移独立合成，禁止隐式覆盖普通输入。
enum class MotionSource : uint8_t { none, locomotion, approach, action, forced };
struct MotionContribution {
    MotionSource source=MotionSource::none;
    Vec3 direction{};
    double distance_m=0,seconds=0,limit_m=0;
    bool slide=false;
    bool active()const noexcept{return source!=MotionSource::none&&std::abs(distance_m)>1e-12&&seconds>0;}
};
// 所有可控角色的物理输入都是同一米制切向位移，跳跃初速度已写入 MotionBodyState。
struct MotionStep {Vec3 delta{};bool slide=false;};
struct MotionPlan {
    MotionContribution forced,primary;
    Pose facing;
    std::optional<Vec3> walk_forward;
    bool waiting=false;
};
inline double approach_gap(double surface_distance,double elevation,double range)noexcept{
    return surface_distance-std::sqrt(std::max(0.,range*range-elevation*elevation));
}
inline void turn_toward(Pose& pose,Vec3 target,double max_radians)noexcept{
    const auto desired=toward(pose.p,target);
    Pose right=pose;turn(right,std::numbers::pi/2);
    const auto angle=std::atan2(dot(right.f,desired),dot(pose.f,desired));
    turn(pose,std::clamp(angle,-max_radians,max_radians));
}
inline Vec3 action_direction(Vec3 origin,std::optional<Vec3> target)noexcept{
    if(!target)return {};
    const Vec3 d{target->x-origin.x,target->y-origin.y,target->z-origin.z};
    const double length=std::sqrt(dot(d,d));
    return length>1e-8?scale(d,1/length):Vec3{};
}
// 同一球面遮挡计算供权威参考查询与客户端已知场景复用。
inline bool surface_segment_blocked(Vec3 a,Vec3 b,std::span<const double> spheres,
    double radius,double margin,bool escape)noexcept{
    const Vec3 d{b.x-a.x,b.y-a.y,b.z-a.z};
    const double len2=dot(d,d);
    constexpr double epsilon=1e-10;
    for(size_t n=0;n+3<spheres.size();n+=4){
        const auto* s=spheres.data()+n;
        const Vec3 v{a.x-s[0],a.y-s[1],a.z-s[2]},end{b.x-s[0],b.y-s[1],b.z-s[2]};
        const double r=radius>0?2*radius*std::sin((s[3]+margin)/(2*radius)):s[3]+margin;
        const auto start2=dot(v,v),end2=dot(end,end);
        const auto t=len2>0?std::clamp(-dot(v,d)/len2,0.,1.):0.;
        const Vec3 closest{v.x+d.x*t,v.y+d.y*t,v.z+d.z*t};
        const auto near2=dot(closest,closest);
        if(escape&&start2<r*r&&end2>start2+epsilon&&near2>=start2-epsilon)continue;
        if(near2<r*r-epsilon)return true;
    }
    return false;
}
struct MotionIntent {
    std::optional<Vec3> movement;
    Vec3 facing{};
    int walk=0,steer=0;
    double speed=0,scale=1,turn_speed=0,water=1;
    bool blocked=false;
};
struct ActorRuntime;
struct StatusState;
struct ActorMotionPort;
struct ActorWorldQuery;
struct AbilityTick;
struct Config;
class AbilitySystem;
class WeaponSystem;
class CombatGeometry;
class ActionSystem;
// 不持有引擎、世界或角色容器。统一意图仲裁、坡度修正、物理反馈和攻击转向。
class MotionController {
public:
    static bool eligible(const ActorRuntime&) noexcept;
    static void select_target(ActorRuntime&,uint64_t,const Config&,const WeaponSystem&,const AbilitySystem&,double range,const ActorWorldQuery&);
    static MotionContribution consume_force(StatusState&,Pose,double dt) noexcept;
    static bool step(ActorRuntime&,ActionSystem&,const ActorMotionPort&,const ActorWorldQuery&);
    static bool prepare_attack(ActorRuntime&,ActionSystem&,const ActorWorldQuery&,bool approaching);
    static void finish_attack(ActorRuntime&,ActionSystem&,const ActorWorldQuery&,const AbilityTick&,bool approaching);
};
}
