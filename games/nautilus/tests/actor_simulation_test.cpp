// 共享固定步的全局屏障、角色顺序、实例时钟与单角色模式，不依赖 Game 或引擎。
#include "nautilus/surface/actor_snapshot.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/ecs/systems/movement_system.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

namespace {
double cooldown(const ActorRuntime& actor){
    for(const auto& effect:actor.reaction.effects.instances())
        if(effect.definition.id==timed::hit_stun_cooldown)return effect.remaining_s;
    return 0;
}
struct Probe {
    ActorWorld& actors;
    std::vector<std::string> events;
    void record(const char* phase,ActorId id=0){
        events.push_back(id?std::string(phase)+std::to_string(id):std::string(phase));
    }
};

void check_motion_commit(const std::filesystem::path& root,const Config& config){
    SystemScheduler scheduler;
    Profiler profiler;
    SceneIndex cells(SphericalSpace{config.radius},scheduler.config().cell_m);
    SpatialSystem spatial(config,scheduler,profiler,cells);
    ActorWorld actors;
    CHECK(actors.append(ActorRuntime(1)));
    auto& actor=actors[0];
    reset_surface_motion(actor);
    spatial.rebuild(actors,{},{});
    Planet planet(root,NAUTILUS_FOREST,42,config.radius);
    gamekit::character::CharacterManager characters;
    MovementSystem movement(config,spatial,actors,characters,planet);
    const auto port=movement.simulation_port();
    const auto initial=actor.pose;
    const auto unchanged=[&]{
        CHECK(actor.pose.p.y==1&&actor.pose.f.z==-1&&actor.supported());
        CHECK(surface_height(actor)==0&&surface_vertical_speed(actor)==0&&!actor.jump_motion.air_jump_ready_);
        CHECK(cells.find(actor.id)->position.y==1);
    };
    // 同编号的外部角色不能通过本地运动端口改写空间索引。
    ActorRuntime foreign(actor.id);
    foreign.pose=place(10,0,config.radius);
    CHECK(!port.submit(port.user,foreign,{{.1,0,0}},motion_step_s));
    unchanged();
    MotionStep step{{.1,0,0},false,false,true,Vec3{0,5,0}};
    CHECK(!port.submit(port.user,actor,step,std::numeric_limits<double>::quiet_NaN()));
    unchanged();
    unsigned calls=0;
    movement.set_player_motion([&](ActorRuntime& a,BodyProfile,Vec3,double,std::span<const MovementSystem::Collider>){
        advance(a.pose,.05/config.radius);
        a.jump_motion.air_jump_ready_=true;
        if(++calls==1){a.pose.f=a.pose.p;return true;}
        if(calls==2)throw std::runtime_error("collision failed");
        return false;
    });
    CHECK(!port.submit(port.user,actor,step,motion_step_s));
    unchanged();
    try{port.submit(port.user,actor,step,motion_step_s);CHECK(false);}catch(const std::runtime_error&){}
    unchanged();
    // 受阻也可能已推进一段有效距离，位姿和索引应同时提交。
    CHECK(!port.submit(port.user,actor,step,motion_step_s));
    CHECK(calls==3&&spatial.distance(initial.p,actor.pose.p)>.04);
    CHECK(spatial.distance(cells.find(actor.id)->position,actor.pose.p)==0);
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto config=load_config(root/"world.yaml");
    check_motion_commit(root,config);
    AbilitySystem abilities;abilities.load(root);
    WeaponSystem weapons;weapons.load(root,abilities);
    ActorWorld actors;
    for(ActorId id:{1,2,4})CHECK(actors.append(ActorRuntime(id)));
    CHECK(actors.append(ActorRuntime(5,{ControllerKind::ai})));
    for(size_t i=0;i<3;++i){
        auto& actor=actors[i];actor.ensure_input();actor.ensure_ability();
        CHECK(actors.acquire(actor.id,i+1,i+1));
    }
    actors[2].behavior.mode=NAUTILUS_REST;
    Probe probe{actors,{}};
    const auto gear=uint32_t(NAUTILUS_GEAR_SWORD+1);
    ActionAccess access{
        [](ActorId)->std::optional<ActionActorFacts>{return ActionActorFacts{true,100.f,100.f,6.f,"settlers"};},
        [](ActorId,float){return true;},
        [gear](ActorId,uint32_t slot){return slot==0?gear:0u;},
        [](ActorId id,uint32_t slot){return slot==0?id+100:uint64_t{0};},
        [gear](ActorId id,uint64_t item){return item==id+100?gear:0u;},
        [](uint32_t){return NAUTILUS_SLOT_MAIN_HAND;},
        [](ActorId,uint64_t,int32_t)->nautilus_error{return NAUTILUS_DENIED;},
        [](ActorId,ActorId target)->std::optional<bool>{
            if(target==90001)return std::nullopt;
            if(target==90002)return false;
            return true;
        }
    };
    ActionEffects effects{&probe,nullptr,
        [](void* u,const ActorCommand& c){static_cast<Probe*>(u)->record("input",c.actor_id);},
        [](void*,uint32_t){}};
    ActionSystem actions(config,actors,std::move(access),weapons,abilities,
        load_action_policies(root/"config/action/policies.yaml"),load_status_rules(root/"config/combat/status_effects.yaml"),effects,surface_spatial_rules(config.radius));
    const auto pending=actions.request_ability({actors[0].id,90001,InputChannel::primary,AbilityIntent::press,false});
    const auto denied=actions.request_ability({actors[0].id,90002,InputChannel::primary,AbilityIntent::press,false});
    CHECK(pending.status==ActionRequestStatus::awaiting_authority&&pending.code()==NAUTILUS_NOT_READY);
    CHECK(denied.status==ActionRequestStatus::rejected&&denied.code()==NAUTILUS_DENIED);
    CHECK(!actors[0].action.state.body().active());
    for(size_t i=0;i<2;++i){
        auto& actor=actors[i];
        CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},actor.id}));
        const auto& t=actor.action.state.body();
        CHECK(t.active()&&t.duration()>motion_step_s);
        // 最后一个固定步必须先完成碰撞和效果提交，再收招。
        actor.action.state.advance(ActionGroup::body, t.duration()-motion_step_s);
        actor.control->actions_.push_back({NAUTILUS_INTERACT,0,{},actor.id});
        timed::apply(actor.reaction.effects,timed::hit_stun_cooldown,.1);
    }
    actors[2].control->actions_.push_back({NAUTILUS_INTERACT,0,{},actors[2].id});
    timed::apply(actors[2].reaction.effects,timed::hit_stun_cooldown,.1);
    ActorSimulation simulation;
    const ActorSimulationPorts ports{
        {&probe,
            [](void* u,const ActorRuntime& a){
                static_cast<Probe*>(u)->record("facts",a.id);
                return ActorMotionFacts{6.,1.};
            },
            [](void*,Pose,double speed){return speed;},
            [](void* u,ActorRuntime& a,const MotionStep&,double dt){
                CHECK(dt==motion_step_s);
                static_cast<Probe*>(u)->record("motion",a.id);return true;
            }
        },
        {},
        {&probe,[](void* u,ActorRuntime& a,const AbilityTick& tick){
                CHECK(tick.execution.is_weapon());
                CHECK(a.action.state.body().active()&&a.action.state.body().complete());
                CHECK(tick.serial==a.action.state.body().serial());
                CHECK(std::abs(tick.elapsed-tick.previous-motion_step_s)<1e-9);
                static_cast<Probe*>(u)->record("commit",a.id);
            }
        },
        &probe,
        [](void*,size_t slot){return slot<2?size_t{1}-slot:slot;},
        [](void* u){static_cast<Probe*>(u)->record("refresh");},
        [](void* u,double dt){CHECK(dt==motion_step_s);static_cast<Probe*>(u)->record("after");},
        [](void* u,double dt){
            CHECK(dt==motion_step_s);
            auto& p=*static_cast<Probe*>(u);
            CHECK(p.actors[0].action.state.body().complete()&&p.actors[1].action.state.body().complete());
            p.record("world");
        }
    };
    auto missing=ports;missing.motion.submit=nullptr;
    const auto progress=actors[0].action.state.body().elapsed();
    try{ActorSimulation::advance_motion(actors[0],actions,missing.motion,missing.world);CHECK(false);}
    catch(const std::invalid_argument&){}
    try{simulation.step(actors,actions,missing);CHECK(false);}catch(const std::invalid_argument&){}
    CHECK(actors[0].action.state.body().elapsed()==progress);
    CHECK(probe.events.empty()&&actors[0].control->actions_.size()==1&&cooldown(actors[0])==.1);
    // 已离场或无效的编号不能回退成全场推进。
    for(ActorId absent:{0,3})simulation.step(actors,actions,ports,nullptr,absent);
    CHECK(probe.events.empty()&&actors[0].control->actions_.size()==1&&cooldown(actors[0])==.1);
    simulation.step(actors,actions,ports);
    const std::vector<std::string> expected{"input2","input1","refresh","facts1","motion1","facts2","motion2",
        "commit2","commit1","after","world"};
    CHECK(probe.events==expected);
    for(size_t i=0;i<2;++i){
        CHECK(!actors[i].action.state.body().active());
        CHECK(std::abs(cooldown(actors[i])-.08)<1e-9);
    }
    CHECK(actors[2].control->actions_.size()==1);
    CHECK(std::abs(cooldown(actors[2])-.08)<1e-9);
    // 单角色使用同一入口，不依赖多角色排序或服务端屏障。
    probe.events.clear();
    auto& actor=actors[0];
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},actor.id}));
    const auto& timeline=actor.action.state.body();
    actor.action.state.advance(ActionGroup::body, timeline.duration()-motion_step_s);
    const ActorSimulationPorts one{ports.motion,ports.world,ports.effects};
    actors[1].control->actions_.push_back({NAUTILUS_INTERACT,0,{},actors[1].id});
    const auto other_cooldown=cooldown(actors[1]),rest_cooldown=cooldown(actors[2]);
    simulation.step(actors,actions,one,nullptr,actor.id);
    const std::vector<std::string> expected_one{"facts1","motion1","commit1"};
    CHECK(probe.events==expected_one&&!timeline.active());
    CHECK(actors[1].control->actions_.size()==1&&cooldown(actors[1])==other_cooldown);
    CHECK(cooldown(actors[2])==rest_cooldown);
    actors[1].control->actions_.clear();

    // 真实攻击规则建立接敌预算：物理端口只返回实际位移，每个 tick 恰好提交一次。
    actor.pose=Pose{};
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},actor.id}));
    const auto stop=weapons.profile(actor.combat->attack_gear_).attack->approach_distance_m;
    Pose destination=actor.pose;advance(destination,(stop+1.)/config.radius);
    struct MotionProbe {
        double radius;
        MotionTarget target;
        bool blocked=false,known=true;
        unsigned calls=0;
    } motion{config.radius,{2,destination.p,surface_frame(destination.p,config.radius),true,true}};
    const ActorSimulationPorts walking{
        {&motion,[](void*,const ActorRuntime&){return ActorMotionFacts{6.,1.};},
            [](void*,Pose,double speed){return speed;},
            [](void* u,ActorRuntime& a,const MotionStep& step,double dt){
                const auto delta=step.delta;
                CHECK(dt==motion_step_s);
                auto& p=*static_cast<MotionProbe*>(u);++p.calls;
                const auto length=std::sqrt(dot(delta,delta));
                if(p.blocked||length<1e-9)return !p.blocked;
                const auto before=a.pose;
                Pose next{before.p,toward(before.p,delta)};advance(next,length/p.radius);
                a.pose={next.p,transport_tangent(before.p,next.p,before.f)};return true;
            }},
        {&motion,nullptr,[](const void* u,const ActorRuntime& a){return surface_frame(a.pose.p,static_cast<const MotionProbe*>(u)->radius);},
            [](const void* u,const ActorRuntime&,ActorId id)->std::optional<MotionTarget>{
                const auto& p=*static_cast<const MotionProbe*>(u);
                if(p.known&&id==p.target.id)return p.target;
                return {};
            },nullptr,nullptr,nullptr,nullptr,true},
        {}
    };
    actions.cancel_attack(actor);actions.set_world_query(walking.world);
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,2,{},actor.id}));
    CHECK(actor.combat->melee_target_==2&&actor.attack_motion.remaining_m>.5);
    const auto initial=actor.pose.p;
    const double budget=actor.attack_motion.remaining_m,elapsed=timeline.elapsed();
    simulation.step(actors,actions,walking,nullptr,actor.id);
    CHECK(motion.calls==1&&actor.attack_motion.remaining_m<budget&&angular(actor.pose.p,initial)>0);
    CHECK(timeline.elapsed()==elapsed);
    // AOI 尚未提供目标时，保留接敌状态，不凭空补充敌人位置。
    motion.known=false;
    const double remaining=actor.attack_motion.remaining_m;
    simulation.step(actors,actions,walking,nullptr,actor.id);
    CHECK(motion.calls==2&&actor.attack_motion.remaining_m==remaining&&timeline.elapsed()==elapsed);
    // 同 tick 中断并恢复：接敌目标、预算、攻击朝向、缓冲输入都必须原样恢复。
    actor.control->actions_.push_back({NAUTILUS_INTERACT,0,{},actor.id});
    actor.combat->attack_damage_scale_=1.25;
    actor.combat->attack_impact_scale_=1.5;
    actor.combat->projectile_charge_=.6;
    actor.combat->aim_ray_=AimRay{scale(actor.pose.p,config.radius+2.),actor.pose.f};
    const auto geometry=CombatGeometry::load(root);
    const SurfacePredictionRules rules{config,weapons,abilities,geometry,
        load_action_policies(root/"config/action/policies.yaml"),
        load_status_rules(root/"config/combat/status_effects.yaml"),{}};
    const std::array<uint64_t,NAUTILUS_SLOT_COUNT> items{};
    const std::array<uint32_t,NAUTILUS_SLOT_COUNT> gears{};
    // 采集目标是完整世界编号，快照不能把旧的数组下标解读为实体。
    const auto resource_snapshot=[&](EntityId id){
        actor.combat->gather_target_=id;
        return encode_surface_actor_snapshot(actor,{true,100.f,100.f,6.f,"settlers"},items,gears,{});
    };
    const auto with_target=resource_snapshot(max_entity_id);
    auto gathering=decode_surface_actor_snapshot(with_target,rules);
    CHECK(gathering&&gathering->actor.combat->gather_target_==max_entity_id);
    CHECK(!decode_surface_actor_snapshot("7"+with_target.substr(1),rules));
    CHECK(!decode_surface_actor_snapshot(resource_snapshot(0),rules));
    CHECK(!decode_surface_actor_snapshot(resource_snapshot(max_entity_id+1),rules));
    actor.combat->gather_target_.reset();
    timed::apply(actor.reaction.effects,timed::super_armor,.5);
    actor.reaction.effects.advance(.1);
    const auto snapshot=encode_surface_actor_snapshot(actor,{true,100.f,100.f,6.f,"settlers"},items,gears,{});
    auto restored=decode_surface_actor_snapshot(snapshot,rules);
    CHECK(restored&&restored->actor.combat->melee_target_==actor.combat->melee_target_);
    CHECK(restored->actor.reaction.effects.capture()==actor.reaction.effects.capture());
    CHECK(restored->actor.reaction.effects.tags()&action_tags::super_armor);
    CHECK(restored->actor.reaction.effects.advance(.4)&&!restored->actor.reaction.effects.contains(timed::super_armor));
    CHECK(actor.reaction.effects.remove_by_effect(timed::super_armor)==1);
    CHECK(restored->actor.attack_motion.remaining_m==remaining);
    CHECK(restored->actor.attack_motion.facing_to.x==actor.attack_motion.facing_to.x);
    CHECK(restored->actor.control->actions_.size()==1);
    CHECK(restored->actor.combat->attack_damage_scale_==1.25);
    CHECK(restored->actor.combat->attack_impact_scale_==1.5);
    CHECK(restored->actor.combat->projectile_charge_==.6);
    CHECK(restored->actor.combat->aim_ray_&&valid_unit(restored->actor.combat->aim_ray_->direction));
    actor.control->actions_.clear();
    // 实际碰撞阻挡后立即结束接敌，开始推进攻击时钟，不补做第二次物理。
    motion.known=true;motion.blocked=true;
    simulation.step(actors,actions,walking,nullptr,actor.id);
    CHECK(motion.calls==3&&actor.attack_motion.remaining_m==0&&timeline.elapsed()>elapsed);
    // 预测没有效果回调也必须消费同一个有效段，不能由权威命中改变动作生命周期。
    actions.cancel_attack(actor);
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},actor.id}));
    unsigned first=0,last=0;
    struct Counts{unsigned* first;unsigned* last;} counts{&first,&last};
    const ActorEffectPort observed{&counts,[](void* u,ActorRuntime& a,const AbilityTick& tick){
        auto& c=*static_cast<Counts*>(u);
        if(tick.first_active){++*c.first;CHECK(a.combat->effect_started_);}
        if(tick.last_active)++*c.last;
    }};
    for(int i=0;i<100&&timeline.active()&&!timeline.complete();++i)
        ActorSimulation::advance_weapon(actor,actions,walking.world,observed,false);
    CHECK(first==1&&last==1&&actor.combat->effect_started_);
    actions.cancel_attack(actor);
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},actor.id}));
    for(int i=0;i<100&&timeline.active()&&!timeline.complete();++i)
        ActorSimulation::advance_weapon(actor,actions,walking.world,{},false);
    CHECK(actor.combat->effect_started_);
    // 权威校正只替换状态，重放尚未确认的输入后应逐字段重现原结果。
    ActorPredictionState local(1);
    local.actor.ensure_input();local.actor.ensure_ability();
    reset_surface_motion(local.actor);
    local.actor.reaction.push={.4,.08,{1,0,0}};
    local.facts={true,100.f,100.f,6.f,"settlers"};
    ActorPrediction prediction(config,weapons,abilities,rules.policies,rules.status,
                               surface_spatial_rules(config.radius),std::move(local));
    const auto capture=[&]{
        return encode_surface_actor_snapshot(prediction.actor(),prediction.facts(),items,gears,{});
    };
    const auto predict=[&](Vec3 direction){
        CHECK(ActorInputController::submit_motion(prediction.actor(),direction,{},NAUTILUS_INPUT_SPRINT,0)==NAUTILUS_OK);
        prediction.step(walking.motion,walking.world);
    };
    motion.blocked=false;motion.calls=0;
    predict({0,0,-1});
    const auto confirmed=capture();
    const auto replay=[&]{
        predict({1,0,0});predict({0,0,1});predict({});
        return capture();
    };
    const auto expected_replay=replay();
    CHECK(motion.calls==4&&expected_replay!=confirmed);
    auto correction=decode_surface_actor_snapshot(confirmed,rules);
    CHECK(correction);
    correction->actor.pose.p.x=std::numeric_limits<double>::quiet_NaN();
    try{prediction.restore(std::move(*correction));CHECK(false);}catch(const std::invalid_argument&){}
    CHECK(capture()==expected_replay);
    for(int i=0;i<2;++i){
        auto state=decode_surface_actor_snapshot(confirmed,rules);
        CHECK(state);
        prediction.restore(std::move(*state));
        CHECK(capture()==confirmed&&motion.calls==4);
    }
    CHECK(replay()==expected_replay&&motion.calls==7);
    std::cout<<"shared actor simulation barriers, approach, recovery, effect consumption and single physics step OK\n";
}
