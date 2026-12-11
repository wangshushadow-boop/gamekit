#include "nautilus/actor/motion_controller.hpp"
#include "nautilus/actor/actor_runtime.hpp"
#include "nautilus/actor/world_query.hpp"
#include <limits>
#include <stdexcept>
#include <utility>
namespace nautilus {
bool MotionController::eligible(const ActorRuntime& a) noexcept {
    return a.present()&&a.mode!=NAUTILUS_REST;
}
MotionContribution MotionController::consume_force(StatusState& st,Pose pose,double dt,const ActorSpatialRules& space) noexcept{
    if(st.push_remaining_s<=1e-9||st.push_remaining_m<=1e-9)return {};
    const double slice=std::min(dt,st.push_remaining_s);
    const double distance=st.push_remaining_m*slice/st.push_remaining_s;
    st.push_remaining_m=std::max(0.,st.push_remaining_m-distance);
    st.push_remaining_s=std::max(0.,st.push_remaining_s-slice);
    st.push_direction=space.project(pose,st.push_direction);
    return {MotionSource::forced,st.push_direction,distance,slice,std::numeric_limits<double>::infinity(),false};
}
namespace {
std::optional<MotionTarget> target_for(const ActorWorldQuery& world,const ActorRuntime& actor,ActorId id){
    return world.target&&id?world.target(world.user,actor,id):std::nullopt;
}
void end_approach(ActorRuntime& actor,const std::optional<MotionTarget>& target,const ActorSpatialRules& space){
    actor.attack_motion.remaining_m=0;actor.attack_motion.facing_from=actor.pose.f;
    if(target&&target->attackable&&space.distance(actor.pose.p,target->position)>.001)
        actor.attack_motion.facing_to=space.direction(actor.pose.p,target->position);
    else actor.attack_motion.facing_to=actor.pose.f;
}
}

namespace {
// 生成主动移动贡献及目标朝向；不执行碰撞，也不修改真实位姿。
MotionContribution locomotion(MotionPlan& plan,const MotionIntent& in,double dt,const ActorSpatialRules& space){
    auto& pose=plan.facing;
    MotionContribution result{MotionSource::locomotion,{},0.,dt,std::numeric_limits<double>::infinity(),true};
    if(in.scale<=0){plan.walk_forward.reset();return {};}
    if(in.movement){
        if(in.walk){result.direction=space.project(pose,*in.movement);result.distance_m=in.speed*in.environment_scale*in.scale*dt;pose.f=result.direction;}
        if(dot(in.facing,in.facing)>0)pose.f=space.project(pose,in.facing);
    }else if(in.walk){
        Pose movement{pose.p,plan.walk_forward.value_or(pose.f)};
        const double offset=in.walk*in.steer*std::numbers::pi/4;
        if(in.steer)space.rotate(movement,offset);
        result.direction=movement.f;result.distance_m=in.walk*in.speed*in.environment_scale*in.scale*dt;
        pose.f=movement.f;
        if(in.steer)space.rotate(movement,-offset);
        plan.walk_forward=movement.f;
    }else{
        plan.walk_forward.reset();
        if(in.steer)space.rotate(pose,in.steer*in.turn_speed*dt);
    }
    return result;
}
// 同一来源选择规则：硬直禁止自主运动；闪避优先；主动输入优先于自动接敌；
// 强制位移可与已准入的自主/动作位移叠加，但接敌在受力期间暂停。
MotionPlan arbitrate(Pose pose,std::optional<Vec3> walk,const MotionIntent& in,DodgeMotion& dodge,
    MotionContribution force,MotionContribution approach,bool waiting,double dt,const ActorSpatialRules& space,
    MotionContribution autonomous={}){
    MotionPlan plan{force,{},pose,walk,waiting};
    if(in.blocked){plan.walk_forward.reset();return plan;}
    if(dodge.active()){
        plan.walk_forward.reset();
        plan.primary={MotionSource::action,space.project(pose,dodge.direction),dodge.advance(dt)*in.environment_scale,dt,
            std::numeric_limits<double>::infinity(),false};
    }else if(approach.active()&&!force.active()&&!in.walk){
        plan.walk_forward.reset();plan.primary=approach;plan.facing.f=approach.direction;
    }else if(autonomous.active()){
        plan.walk_forward.reset();plan.primary=autonomous;
        plan.primary.direction=space.project(pose,autonomous.direction);plan.facing.f=plan.primary.direction;
    }else if(!waiting||in.walk){
        plan.primary=locomotion(plan,in,dt,space);
    }else plan.walk_forward.reset();
    return plan;
}
Vec3 displacement(const MotionContribution& c,Pose pose,const ActorMotionPort& port){
    if(!c.active())return {};
    const auto speed=port.adjust_speed?port.adjust_speed(port.user,{pose.p,c.direction},c.distance_m/c.seconds):c.distance_m/c.seconds;
    return scale(c.direction,std::clamp(speed*c.seconds,-c.limit_m,c.limit_m));
}
// 武装、轻量角色与自身冲撞共用唯一一次米制位移提交。物理可按场景及身体选择实现。
Vec3 submit_plan(ActorRuntime& actor,const MotionPlan& plan,const ActorMotionPort& port,
    const ActorSpatialRules& space,double dt,bool controlled){
    const auto before=actor.pose;
    const auto forced_delta=displacement(plan.forced,before,port);
    const auto primary_delta=displacement(plan.primary,before,port);
    actor.pose.f=plan.facing.f;
    const auto launch=std::exchange(actor.requested_launch_velocity,{});
    if(controlled||actor.detached()||launch||plan.primary.active()||plan.forced.active()){
        const bool keep_facing=controlled||plan.forced.active()||plan.primary.source==MotionSource::action;
        const bool moved=port.submit(port.user,actor,{add(forced_delta,primary_delta),
            plan.primary.slide&&!plan.forced.active(),plan.primary.avoid&&!plan.forced.active(),keep_facing,launch},dt);
        actor.motion_feedback={plan.primary.active()?plan.primary.source:plan.forced.source,moved};
        if(!controlled&&actor.mode==NAUTILUS_IDLE&&space.distance(before.p,actor.pose.p)<1e-5)
            actor.pose.f=space.transport(before.p,actor.pose.p,before.f);
    }
    if(plan.forced.active())actor.status.push_direction=space.transport(before.p,actor.pose.p,plan.forced.direction);
    return primary_delta;
}
}
bool MotionController::step(ActorRuntime& actor,ActorMotionInput input,const ActorMotionPort& port,const ActorWorldQuery& world,const ActorSpatialRules& space){
    if(!eligible(actor))return false;
    constexpr double dt=motion_step_s;
    actor.motion_feedback={};
    auto autonomous=std::exchange(actor.autonomous_motion,{});
    if(actor.attack_motion.requested_facing){
        actor.pose.f=space.project(actor.pose,*actor.attack_motion.requested_facing);
        actor.attack_motion.requested_facing.reset();
    }
    if(!port.submit){actor.attack_motion.cancel();actor.requested_launch_velocity.reset();return false;}
    const auto before=actor.pose;
    auto force=consume_force(actor.status,before,dt,space);
    const auto& intent=input.intent;
    auto& dodge=input.dodge;
    const auto& attack=input.attack;
    if(input.exclusive_action){
        autonomous=input.action_motion;
        if(autonomous.active())autonomous.direction=before.f;
    }
    MotionContribution approach;
    bool waiting=false;
    std::optional<MotionTarget> target;
    if(actor.attack_motion.approaching()&&attack.active&&!intent.blocked&&!dodge.active()){
        target=target_for(world,actor,attack.target);
        if(intent.walk||actor.detached())end_approach(actor,target,space);
        else if(force.active())waiting=true;
        else if(!target){
            if(world.partial_world&&attack.target)waiting=true;
            else end_approach(actor,target,space);
        }else{
            const auto relation=world.frame?space.relative(before,world.frame(world.user,actor),target->position,target->frame):SpatialRelation{};
            const double gap=world.frame?space.approach_gap(relation,attack.stop_m):0.;
            if(target->attackable&&target->visible&&gap>0&&relation.path_m<=attack.max_approach_m){
                const double speed=intent.speed*intent.environment_scale;
                const double pace=attack.preparing?speed*std::clamp(gap/.6,.35,1.):speed;
                approach={MotionSource::approach,relation.direction,pace*dt,dt,std::min(gap+.01,actor.attack_motion.remaining_m),false};
            }
            if(!approach.active())end_approach(actor,target,space);
        }
    }
    const auto walk=actor.control&&input.continuous?actor.control->walk_forward_:std::optional<Vec3>{};
    auto plan=arbitrate(actor.pose,walk,intent,dodge,force,approach,waiting,dt,space,autonomous);
    const auto primary_delta=submit_plan(actor,plan,port,space,dt,input.continuous);
    if(actor.control&&input.continuous){
        actor.control->walk_forward_=plan.walk_forward?std::optional<Vec3>(space.transport(before.p,actor.pose.p,*plan.walk_forward)):std::nullopt;
        if(dodge.command)actor.control->dodge_direction_=space.transport(before.p,actor.pose.p,dodge.direction);
    }
    if(approach.active()&&plan.primary.source==MotionSource::approach&&plan.primary.active()){
        const double progress=space.progress(before.p,actor.pose.p,plan.primary.direction);
        const double wanted=std::sqrt(dot(primary_delta,primary_delta));
        if(progress>std::max(1e-6,wanted*.01)){
            actor.attack_motion.remaining_m=std::max(0.,actor.attack_motion.remaining_m-progress);
            actor.attack_motion.facing_from=actor.attack_motion.facing_to=actor.pose.f;
            if(actor.attack_motion.remaining_m>1e-6)return true;
        }
        end_approach(actor,target,space);
    }
    return plan.waiting;
}
void MotionController::prepare_facing(ActorRuntime& actor,const AttackMotionFacts& attack,const ActorWorldQuery& world,const ActorSpatialRules& space,bool approaching){
    if(!attack.active||actor.status.staggered()||approaching)return;
    const auto target=target_for(world,actor,attack.target);
    if(actor.attack_motion.approaching())end_approach(actor,target,space);
    if(attack.preparing&&target){
        const double d=space.distance(actor.pose.p,target->position);
        if(target->attackable&&target->visible&&d>.001&&d<=attack.max_approach_m)
            space.face(actor.pose,space.direction(actor.pose.p,target->position),attack.turn_speed*motion_step_s*3.);
        actor.attack_motion.facing_from=actor.attack_motion.facing_to=actor.pose.f;
    }
}
void MotionController::finish_facing(ActorRuntime& actor,const AttackMotionFacts& attack,const ActorWorldQuery& world,const ActorSpatialRules& space,const AbilityTick& tick,bool approaching){
    if(approaching||tick.serial!=actor.state.body().timeline.serial()||tick.elapsed<=tick.previous||
        tick.previous>=attack.windup_s||attack.windup_s<=0)return;
    const auto target=target_for(world,actor,attack.target);
    if(!target||!target->attackable)return;
    const double t=std::clamp(tick.elapsed/attack.windup_s,0.,1.);
    actor.pose.f=space.blend(actor.pose,actor.attack_motion.facing_from,actor.attack_motion.facing_to,t);
}
}
