#include "nautilus/actor/actor_simulation.hpp"
#include <limits>
#include <stdexcept>
#include <utility>
namespace nautilus {
bool MotionController::eligible(const ActorRuntime& a) noexcept {
    return a.present()&&a.mode!=NAUTILUS_REST;
}
void MotionController::cancel_attack_motion(ActorRuntime& actor) noexcept {actor.attack_motion={};}
void MotionController::face_target(ActorRuntime& actor,Vec3 position,const ActorSpatialRules& space) noexcept{
    if(space.distance(actor.pose.p,position)>.001)actor.pose.f=space.direction(actor.pose.p,position);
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
void MotionController::select_target(ActorRuntime& owner,uint64_t locked_id,const Config& config,const WeaponSystem& weapons,
    const AbilitySystem& abilities,double range,const ActorWorldQuery& world,const ActorSpatialRules& space){
    if(!owner.combat||locked_id==UINT64_MAX||!world.target||!world.frame)return;
    const auto frame=world.frame(world.user,owner);
    auto& combat=*owner.combat;
    const auto& pose=owner.pose;
    const auto& attack=weapons.profile(combat.attack_gear_).attack;
    if(!attack)return;
    const double stop=attack->approach_distance_m;
    if(owner.player_controlled()&&!locked_id&&weapons.gathers(combat.attack_gear_,abilities))
        combat.gather_target_=nearest_gather_resource(owner,config,world,std::nullopt,true,space);
    const auto ids=locked_id?std::vector<ActorId>{locked_id}:world.nearby?world.nearby(world.user,owner.pose.p,std::max(range,config.melee_assist_range_m)):std::vector<ActorId>{};
    bool rear=false;
    double best_distance=std::numeric_limits<double>::infinity(),best_angle=best_distance;
    for(const auto id:ids){
        if(id==owner.id)continue;
        const auto fact=world.target(world.user,owner,id);
        if(!fact||!fact->attackable)continue;
        const auto& target=*fact;
        const auto relation=space.relative(pose,frame,target.position,target.frame);
        const double d=relation.path_m,separation=relation.range_m;
        if(separation>std::max(range,config.melee_assist_range_m))continue;
        ++combat.attack_debug_.near_targets;
        if(!target.visible){++combat.attack_debug_.selection_occluded;continue;}
        const auto direction=relation.direction;
        const double angle=angular(pose.f,direction)*180/std::numbers::pi;
        const bool behind=owner.player_controlled()&&!locked_id&&separation<=range&&angle>90.;
        if(!behind&&(rear||combat.gather_target_))continue;
        if(!behind&&owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS&&!locked_id&&angle>config.attack_assist_angle_deg){
            ++combat.attack_debug_.selection_angle;continue;
        }
        if(behind==rear&&(separation>best_distance||(separation==best_distance&&
            (angle>best_angle||(angle==best_angle&&target.id>=combat.melee_target_.value_or(UINT64_MAX))))))continue;
        rear=behind;best_distance=separation;best_angle=angle;
        combat.melee_target_=target.id;
        combat.attack_debug_.target_id=target.id;combat.attack_debug_.target_distance_m=d;
        owner.attack_motion.facing_from=pose.f;owner.attack_motion.facing_to=direction;
        owner.attack_motion.remaining_m=!owner.airborne()&&(!owner.control||!owner.control->walk_)&&separation>stop?
            std::max(0.,space.approach_gap(relation,stop)+.01):0.;
    }
    if(rear){combat.gather_target_.reset();owner.pose.f=owner.attack_motion.facing_from=owner.attack_motion.facing_to;}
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
    if(controlled||plan.primary.active()||plan.forced.active()){
        const bool keep_facing=controlled||plan.forced.active()||plan.primary.source==MotionSource::action;
        const bool moved=port.submit(port.user,actor,{add(forced_delta,primary_delta),
            plan.primary.slide&&!plan.forced.active(),plan.primary.avoid&&!plan.forced.active(),keep_facing},dt);
        actor.motion_feedback={plan.primary.active()?plan.primary.source:plan.forced.source,moved};
        if(!controlled&&actor.mode==NAUTILUS_IDLE&&space.distance(before.p,actor.pose.p)<1e-5)
            actor.pose.f=space.transport(before.p,actor.pose.p,before.f);
    }
    if(plan.forced.active())actor.status.push_direction=space.transport(before.p,actor.pose.p,plan.forced.direction);
    return primary_delta;
}
}
bool MotionController::step(ActorRuntime& actor,ActionSystem& actions,const ActorMotionPort& port,const ActorWorldQuery& world){
    if(!eligible(actor))return false;
    constexpr double dt=motion_step_s;
    const auto& cfg=actions.ctx_.config_;const auto& space=actions.spatial_rules();
    actor.motion_feedback={};
    auto autonomous=std::exchange(actor.autonomous_motion,{});
    // 不提供运动能力的场景仍可推进动作和非空间能力；不伪造物理反馈。
    if(!port.submit){cancel_attack_motion(actor);return false;}
    const auto before=actor.pose;
    auto force=consume_force(actor.status,before,dt,space);
    const auto execution=actions.execution(actor);
    if(!actor.control||execution.kind==AbilityKind::contact_charge){
        MotionIntent intent;
        intent.blocked=actor.status.staggered()&&actions.status_rules().hit_stun_pauses;
        if(execution.kind==AbilityKind::contact_charge&&execution.phase==AbilityPhase::active){
            autonomous={MotionSource::action,before.f,cfg.charge_speed*dt,dt,std::numeric_limits<double>::infinity(),false,false};
        }
        DodgeMotion dodge;
        const auto plan=arbitrate(before,{},intent,dodge,force,{},false,dt,space,autonomous);
        submit_plan(actor,plan,port,space,dt,false);
        return false;
    }
    const auto facts=port.facts?port.facts(port.user,actor):ActorMotionFacts{};
    const auto intent=actions.prepare_motion(actor,dt,facts.walk_speed,facts.environment_scale,
        actions.has_projectile(actions.movement_attack_gear(actor)));
    auto& input=*actor.control;auto& c=*actor.combat;
    auto dodge=actions.begin_dodge_step(actor,dt);
    MotionContribution approach;
    bool waiting=false;
    std::optional<MotionTarget> target;
    if(actor.attack_motion.remaining_m>0&&actions.attack_remaining(actor)>0&&!actor.status.staggered()&&!dodge.active()){
        target=target_for(world,actor,c.melee_target_.value_or(0));
        if(input.walk_||actor.airborne())end_approach(actor,target,space);
        else if(force.active())waiting=true;
        else if(!target){
            if(world.partial_world&&c.melee_target_)waiting=true;
            else end_approach(actor,target,space);
        }else{
            const auto& profile=actions.ctx_.weapon_system_.profile(c.attack_gear_).attack;
            const auto relation=world.frame?space.relative(before,world.frame(world.user,actor),target->position,target->frame):SpatialRelation{};
            const double d=relation.path_m;
            const double gap=profile&&world.frame?space.approach_gap(relation,profile->approach_distance_m):0.;
            if(target->attackable&&target->visible&&gap>0&&d<=std::max(cfg.melee_assist_range_m,actions.attack_range(actor))){
                const double speed=intent.speed*intent.environment_scale;
                const double pace=actor.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS?speed*std::clamp(gap/.6,.35,1.):speed;
                approach={MotionSource::approach,relation.direction,pace*dt,dt,std::min(gap+.01,actor.attack_motion.remaining_m),false};
            }
            if(!approach.active())end_approach(actor,target,space);
        }
    }
    auto plan=arbitrate(actor.pose,input.walk_forward_,intent,dodge,force,approach,waiting,dt,space);
    const auto primary_delta=submit_plan(actor,plan,port,space,dt,true);
    input.walk_forward_=plan.walk_forward?std::optional<Vec3>(space.transport(before.p,actor.pose.p,*plan.walk_forward)):std::nullopt;
    if(dodge.command)input.dodge_direction_=space.transport(before.p,actor.pose.p,dodge.direction);
    if(plan.primary.source==MotionSource::approach&&plan.primary.active()){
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
bool MotionController::prepare_attack(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,bool approaching){
    const auto& cfg=actions.ctx_.config_;const auto& space=actions.spatial_rules();
    const auto active=actions.execution(actor);auto& c=*actor.combat;
    if(active.kind==AbilityKind::none||active.phase==AbilityPhase::approach||approaching)c.action_direction_={};
    else if(active.tracks_direction()&&active.gear&&(!c.effect_started_||active.kind==AbilityKind::aim)&&world.geometry){
        if(const auto aim=resolve_actor_aim(actor,active,actions.ctx_.weapon_system_,world))c.action_direction_=action_direction(aim->origin,aim->point);
    }
    if(!active.is_weapon()||actor.status.staggered())return approaching;
    if(world.partial_world&&active.kind==AbilityKind::projectile&&!c.effect_started_&&active.target&&active.target!=UINT64_MAX&&
        !target_for(world,actor,active.target))approaching=true;
    const auto target=target_for(world,actor,c.melee_target_.value_or(0));
    if(world.partial_world&&actor.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS&&
        c.attack_press_target_&&c.attack_press_target_!=UINT64_MAX&&!target_for(world,actor,c.attack_press_target_))approaching=true;
    if(!approaching&&actor.attack_motion.remaining_m>0)end_approach(actor,target,space);
    if(!approaching&&actor.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS&&target){
        const double d=space.distance(actor.pose.p,target->position);
        if(target->attackable&&target->visible&&d>.001&&d<=cfg.melee_assist_range_m)
            space.face(actor.pose,space.direction(actor.pose.p,target->position),cfg.turn_speed*motion_step_s*3.);
        actor.attack_motion.facing_from=actor.attack_motion.facing_to=actor.pose.f;
    }
    return approaching;
}
void MotionController::finish_attack(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const AbilityTick& tick,bool approaching){
    auto& c=*actor.combat;
    if(approaching||tick.serial!=actor.state.body().timeline.serial()||tick.elapsed<=tick.previous||
        tick.previous>=c.attack_windup_||c.attack_windup_<=0)return;
    const auto target=target_for(world,actor,c.melee_target_.value_or(0));
    if(!target||!target->attackable)return;
    const double t=std::clamp(tick.elapsed/c.attack_windup_,0.,1.);
    actor.pose.f=actions.spatial_rules().blend(actor.pose,actor.attack_motion.facing_from,actor.attack_motion.facing_to,t);
}
}
