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
struct MotionIntent {
    std::optional<Vec3> movement;
    Vec3 facing{};
    int walk=0,steer=0;
    double speed=0,scale=1,turn_speed=0,water=1;
    bool blocked=false;
};
// move 统一接收未修正坡度的米制位移。物理后端或参考后端负责实际碰撞。
// 相同分支顺序用于在线角色、武装 NPC 及客户端；闪避方向与身体朝向分离。
template<class Move>
void drive_motion(Pose& pose,std::optional<Vec3>& walk_forward,const MotionIntent& in,DodgeMotion& dodge,double dt,Move&& move){
    if(in.blocked){walk_forward.reset();return;}
    if(dodge.active()){
        walk_forward.reset();
        const auto before=pose;
        const auto direction=toward(before.p,dodge.direction);
        move(direction,dodge.advance(dt)*in.water,false);
        dodge.direction=transport_tangent(before.p,pose.p,direction);
        pose.f=transport_tangent(before.p,pose.p,before.f);
    }else if(in.scale<=0){
        walk_forward.reset();
    }else if(in.movement){
        if(in.walk)move(toward(pose.p,*in.movement),in.speed*in.water*in.scale*dt,true);
        if(dot(in.facing,in.facing)>0)pose.f=toward(pose.p,in.facing);
    }else if(in.walk){
        Pose movement{pose.p,walk_forward.value_or(pose.f)};
        const double offset=in.walk*in.steer*std::numbers::pi/4;
        if(in.steer)turn(movement,offset);
        const auto facing=movement.f;
        move(facing,in.walk*in.speed*in.water*in.scale*dt,true);
        pose.f=toward(pose.p,facing);
        movement=pose;
        if(in.steer)turn(movement,-offset);
        walk_forward=movement.f;
    }else{
        walk_forward.reset();
        if(in.steer)turn(pose,in.steer*in.turn_speed*dt);
    }
}

// Jolt 固定步编排：先将动作意图转换成切向位移，再只提交一次物理步。
// 外部强制位移由权威提供；预测传零。回调只读取地形或执行本端独立物理场景。
template<class GroundSpeed,class Step>
void step_physical_motion(MotionBodyState& body,std::optional<Vec3>& walk_forward,
                          const MotionIntent& intent,DodgeMotion& dodge,double dt,Vec3 delta,
                          GroundSpeed&& ground_speed,Step&& step){
    const auto before=body.pose.p;
    drive_motion(body.pose,walk_forward,intent,dodge,dt,[&](Vec3 direction,double distance,bool){
        body.pose.f=direction;
        const auto displacement=scale(direction,ground_speed({body.pose.p,direction},distance/dt)*dt);
        delta={delta.x+displacement.x,delta.y+displacement.y,delta.z+displacement.z};
    });
    step(delta,dt);
    if(dodge.command)dodge.direction=transport_tangent(before,body.pose.p,dodge.direction);
}
}
