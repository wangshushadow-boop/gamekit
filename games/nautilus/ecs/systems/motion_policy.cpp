#include "nautilus/ecs/systems/motion_policy.hpp"
#include "gamekit/movement/motion.hpp"
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
struct MotionPlan {
    MotionContribution forced,primary;
    Pose facing;
    std::optional<Vec3> walk_forward;
    bool waiting=false;
};
std::optional<MotionTarget> target_for(const MotionPort& port,uint64_t id){
    return port.target&&id?port.target(port.user,id):std::nullopt;
}
void end_approach(MotionState& actor,const std::optional<MotionTarget>& target,const ActorSpatialRules& space){
    actor.attack_motion.remaining_m=0;actor.attack_motion.facing_from=actor.pose.f;
    if(target&&target->attackable&&space.distance(actor.pose.p,target->position)>.001)
        actor.attack_motion.facing_to=space.direction(actor.pose.p,target->position);
    else actor.attack_motion.facing_to=actor.pose.f;
}

// 生成主动移动贡献及目标朝向；不执行碰撞，也不修改真实位姿。
MotionContribution locomotion(MotionPlan& plan,const MotionIntent& in,double dt,const ActorSpatialRules& space){
    auto& pose=plan.facing;
    MotionContribution result{MotionSource::locomotion,{},0.,dt,std::numeric_limits<double>::infinity(),true};
    if(in.scale<=0){plan.walk_forward.reset();return {};}
    if(in.movement){
        // 显式方向取代按键行走基准，切回按键时从当前朝向重新起步。
        plan.walk_forward.reset();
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
// 只在游戏层解释击退方向和持续时间，换参考系后再沿实际路径传输方向。
MotionContribution advance_push(PushMotion& push,Pose pose,double dt,const ActorSpatialRules& space){
    if(push.push_remaining_s<=1e-9||push.push_remaining_m<=1e-9)return {};
    const auto step=gamekit::movement::step_distance(push.push_remaining_m,push.push_remaining_s,dt);
    if(step.seconds==0)return {};
    push.push_remaining_s-=step.seconds;
    push.push_remaining_m-=step.distance_m;
    push.push_direction=space.project(pose,push.push_direction);
    return {MotionSource::forced,push.push_direction,step.distance_m,step.seconds,
            std::numeric_limits<double>::infinity()};
}

Vec3 planned_delta(const MotionContribution& motion,Pose pose,const MotionPort& port){
    if(!motion.active()||!(motion.limit_m>=0))return {};
    double speed=motion.distance_m/motion.seconds;
    if(port.adjust_speed)speed=port.adjust_speed(port.user,{pose.p,motion.direction},speed);
    return gamekit::movement::displacement(motion.direction,speed,motion.seconds,motion.limit_m);
}

// 武装、轻量角色与自身冲撞共用唯一一次米制位移提交。物理可按场景及身体选择实现。
Vec3 submit_plan(MotionState& actor,const MotionPlan& plan,const MotionPort& port,
    const ActorSpatialRules& space,double dt,bool controlled,PushMotion& force){
    const auto before=actor.pose;
    const auto forced_delta=planned_delta(plan.forced,before,port);
    const auto primary_delta=planned_delta(plan.primary,before,port);
    actor.pose.f=plan.facing.f;
    const auto launch=std::exchange(actor.requested_launch_velocity,{});
    if(controlled||actor.detached()||launch||plan.primary.active()||plan.forced.active()){
        const bool keep_facing=controlled||plan.forced.active()||plan.primary.source==MotionSource::action;
        const bool moved=port.submit(port.user,actor,{add(forced_delta,primary_delta),
            plan.primary.slide&&!plan.forced.active(),plan.primary.avoid&&!plan.forced.active(),keep_facing,launch},dt);
        actor.motion_feedback={plan.primary.active()?plan.primary.source:plan.forced.source,moved};
        if(!controlled&&port.restore_idle_facing&&space.distance(before.p,actor.pose.p)<1e-5)
            actor.pose.f=space.transport(before.p,actor.pose.p,before.f);
    }
    if(plan.forced.active())force.push_direction=space.transport(before.p,actor.pose.p,plan.forced.direction);
    return primary_delta;
}
}
bool step_motion(MotionState& actor,ActorMotionInput input,PushMotion& push,Steering* control,
          const MotionPort& port,const ActorSpatialRules& space,double dt){
    if(!std::isfinite(dt)||dt<=0)throw std::invalid_argument("运动步长必须为正");
    if(!port.submit)throw std::invalid_argument("运动步缺少提交回调");
    actor.motion_feedback={};
    auto autonomous=std::exchange(actor.autonomous_motion,{});
    if(actor.attack_motion.requested_facing){
        actor.pose.f=space.project(actor.pose,*actor.attack_motion.requested_facing);
        actor.attack_motion.requested_facing.reset();
    }
    const auto before=actor.pose;
    auto force=advance_push(push,before,dt,space);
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
        target=target_for(port,attack.target);
        if(intent.walk||actor.detached())end_approach(actor,target,space);
        else if(force.active())waiting=true;
        else if(!target){
            if(port.partial_world&&attack.target)waiting=true;
            else end_approach(actor,target,space);
        }else{
            const auto relation=port.frame?space.relative(before,port.frame(port.user),target->position,target->frame):SpatialRelation{};
            const double gap=port.frame?space.approach_gap(relation,attack.stop_m):0.;
            if(target->attackable&&target->visible&&gap>0&&relation.path_m<=attack.max_approach_m){
                const double speed=intent.speed*intent.environment_scale;
                const double pace=attack.preparing?speed*std::clamp(gap/std::max(1e-9,attack.slow_range_m),std::clamp(attack.min_speed_scale,0.,1.),1.):speed;
                approach={MotionSource::approach,relation.direction,pace*dt,dt,std::min(gap+std::max(0.,attack.arrival_margin_m),actor.attack_motion.remaining_m),false};
            }
            if(!approach.active())end_approach(actor,target,space);
        }
    }
    const auto walk=control&&input.continuous?control->walk_forward_:std::optional<Vec3>{};
    auto plan=arbitrate(actor.pose,walk,intent,dodge,force,approach,waiting,dt,space,autonomous);
    const auto primary_delta=submit_plan(actor,plan,port,space,dt,input.continuous,push);
    if(control&&input.continuous){
        control->walk_forward_=plan.walk_forward?std::optional<Vec3>(space.transport(before.p,actor.pose.p,*plan.walk_forward)):std::nullopt;
        if(dodge.command!=Curve::none)control->dodge_direction_=space.transport(before.p,actor.pose.p,dodge.direction);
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
void prepare_facing(MotionState& actor,const AttackMotionFacts& attack,const MotionPort& port,const ActorSpatialRules& space,double dt){
    if(!attack.active)return;
    const auto target=target_for(port,attack.target);
    if(actor.attack_motion.approaching())end_approach(actor,target,space);
    if(attack.preparing&&target){
        const double d=space.distance(actor.pose.p,target->position);
        if(target->attackable&&target->visible&&d>.001&&d<=attack.max_approach_m)
            space.face(actor.pose,space.direction(actor.pose.p,target->position),attack.turn_speed*dt*attack.turn_multiplier);
        actor.attack_motion.facing_from=actor.attack_motion.facing_to=actor.pose.f;
    }
}
void finish_facing(MotionState& actor,const AttackMotionFacts& attack,const MotionPort& port,const ActorSpatialRules& space,double previous,double elapsed){
    if(elapsed<=previous||
        previous>=attack.windup_s||attack.windup_s<=0)return;
    const auto target=target_for(port,attack.target);
    if(!target||!target->attackable)return;
    const double t=std::clamp(elapsed/attack.windup_s,0.,1.);
    actor.pose.f=space.blend(actor.pose,actor.attack_motion.facing_from,actor.attack_motion.facing_to,t);
}
}
