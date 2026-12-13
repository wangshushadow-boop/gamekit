#include "nautilus/business/simulation/motion.hpp"
#include <stdexcept>
using namespace nautilus;
using namespace nautilus::business::simulation::motion;
int main(){
    static constexpr ActorSpatialRules::Operations ops{
        [](const void*,Vec3 a,Vec3 b)noexcept{return std::abs(a.x-b.x);},
        [](const void*,Vec3,Vec3)noexcept{return Vec3{1,0,0};},
        [](const void*,Pose,Vec3 d)noexcept{return d;},
        [](const void*,Pose&,double)noexcept{},
        [](const void*,Vec3,Vec3,Vec3 d)noexcept{return d;},
        [](const void*,Vec3 a,Vec3 b,Vec3)noexcept{return b.x-a.x;},
        [](const void*,Pose,SpatialFrame,Vec3,SpatialFrame)noexcept{return SpatialRelation{3,3,0,{1,0,0}};},
        [](const void*,const SpatialRelation& r,double stop)noexcept{return r.path_m-stop;},
        [](const void*,Pose&,Vec3,double)noexcept{},
        [](const void*,Pose,Vec3,Vec3 d,double)noexcept{return d;}
    };
    auto missing=ops;
    missing.project=nullptr;
    try{ActorSpatialRules invalid(nullptr,missing);return 10;}catch(const std::invalid_argument&){}
    ActorSpatialRules space(nullptr,ops);
    MotionState body;
    Steering steering;
    PushMotion force{1,.1,{0,0,1}};
    ActorMotionInput input;
    input.continuous=true;
    input.intent.walk=1;
    input.intent.movement=Vec3{1,0,0};
    input.intent.speed=5;
    int calls=0;
    MotionPort port;
    // 缺少提交端口时，保留位姿、待发射速度、接近、自动运动和外力，补齐后只推进一次。
    MotionState pending;
    pending.pose.f={0,0,1};
    pending.motion_feedback={MotionSource::forced,true};
    pending.attack_motion.request({0,0,1},{1,0,0},3,true);
    pending.requested_launch_velocity=Vec3{0,5,0};
    pending.autonomous_motion={MotionSource::action,{1,0,0},1,.1,1};
    try{step_motion(pending,{},force,&steering,port,space,.1);return 7;}
    catch(const std::invalid_argument&){}
    if(pending.pose.f.z!=1||!pending.attack_motion.requested_facing||
       pending.attack_motion.remaining_m!=3||pending.autonomous_motion.distance_m!=1||
       !pending.requested_launch_velocity||pending.requested_launch_velocity->y!=5||
       !pending.motion_feedback.moved||force.push_remaining_m!=1||force.push_remaining_s!=.1)return 8;
    port.user=&calls;
    port.submit=[](void*,MotionBodyState& b,const MotionStep&,double){
        b.pose.f={};
        return MotionResult::rejected;
    };
    try{step_motion(pending,{},force,&steering,port,space,.1);return 12;}
    catch(const std::runtime_error&){}
    if(pending.pose.f.z!=1||!pending.attack_motion.requested_facing||!pending.requested_launch_velocity||
       !pending.autonomous_motion.active()||!pending.motion_feedback.moved||force.push_remaining_m!=1||
       force.push_remaining_s!=.1)return 13;
    port.submit=[](void* user,MotionBodyState& b,const MotionStep& s,double){
        ++*static_cast<int*>(user);
        b.pose.p=add(b.pose.p,s.delta);
        return MotionResult::moved;
    };
    PushMotion none{};
    step_motion(pending,{},none,nullptr,port,space,.1);
    if(calls!=1||pending.pose.p.x!=1||pending.requested_launch_velocity||pending.autonomous_motion.active())return 9;
    calls=0;
    step_motion(body,input,force,&steering,port,space,.1);
    if(calls!=1||body.pose.p.x!=.5||body.pose.p.z!=1||force.push_remaining_m!=0)return 1;
    input.dodge={Curve::smooth,0,.2,2,{0,0,1}};
    step_motion(body,input,force,&steering,port,space,.1);
    if(calls!=2||body.pose.p.x!=.5||body.pose.p.z!=2)return 2;
    body.support.launch_axis={0,1,0};
    body.jump_motion.tick(true,.5,1);
    body.jump_motion.command(body,JumpInput::release,true,1,2,6);
    if(!body.requested_launch_velocity||body.requested_launch_velocity->y!=4)return 3;
    body.requested_launch_velocity.reset();
    body.attack_motion.request(body.pose.f,{1,0,0},2);
    input={};input.attack={42,1,5,0,0,true,false};input.intent.speed=5;
    port.partial_world=true;
    if(!step_motion(body,input,force,nullptr,port,space,.1)||body.attack_motion.remaining_m!=2)return 5;
    port.frame=[](void*){return SpatialFrame{};};
    port.target=[](void*,uint64_t id)->std::optional<MotionTarget>{return MotionTarget{id,{4,0,0},{},true,true};};
    if(!step_motion(body,input,force,nullptr,port,space,.1)||body.attack_motion.remaining_m!=1.5)return 6;
    // 从按键行走切换到方向输入，再恢复按键时应沿新朝向前进。
    MotionState walker;
    input={};input.continuous=true;input.intent.walk=1;input.intent.speed=5;
    step_motion(walker,input,none,&steering,port,space,.1);
    input.intent.movement=Vec3{1,0,0};
    step_motion(walker,input,none,&steering,port,space,.1);
    input.intent.movement.reset();
    step_motion(walker,input,none,&steering,port,space,.1);
    if(walker.pose.p.x!=1||walker.pose.p.z!=-.5)return 11;
}
