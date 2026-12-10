// 共享固定步的全局屏障、角色顺序、实例时钟与单角色模式，不依赖 Game 或引擎。
#include "nautilus/actor/actor_simulation.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

namespace {
struct Probe {
    ActorRegistry& actors;
    std::vector<std::string> events;
    void record(const char* phase,ActorId id=0){
        events.push_back(id?std::string(phase)+std::to_string(id):std::string(phase));
    }
};
}

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto config=load_config(root/"world.yaml");
    AbilitySystem abilities;abilities.load(root);
    WeaponSystem weapons;weapons.load(root,abilities);
    ActorRegistry actors(5);
    for(size_t i=0;i<actors.size();++i)actors.assign_id(i,i+1);
    for(size_t i=0;i<4;++i){
        auto& actor=actors[i];actor.enable_weapon_control();
        actor.player_id=i+1;actor.session=i+1;
    }
    actors[2].session=0; // 离线角色
    actors[3].mode=NAUTILUS_REST; // 死亡角色
    // 第五个角色没有输入/武器控制组件，留给生态系统。
    Probe probe{actors,{}};
    const auto gear=uint32_t(NAUTILUS_GEAR_SWORD+1);
    ActionAccess access{
        [](ActorId)->std::optional<ActionActorFacts>{return ActionActorFacts{true,100.f,100.f,6.f,"settlers"};},
        [](ActorId,float){return true;},
        [gear](ActorId,uint32_t slot){return slot==0?gear:0u;},
        [](ActorId id,uint32_t slot){return slot==0?id+100:uint64_t{0};},
        [gear](ActorId id,uint64_t item){return item==id+100?gear:0u;},
        [](uint32_t){return gamekit::equipment::Slot::main_hand;},
        [](ActorId,uint64_t,int32_t)->nautilus_error{return NAUTILUS_DENIED;},
        [](Vec3,Vec3){return true;}
    };
    ActionEffects effects{&probe,[](void*,const AbilityEffect&){},
        [](void* u,const ActorCommand& c){static_cast<Probe*>(u)->record("input",c.actor_id);},
        [](void*,uint32_t){}};
    ActionSystem actions(config,actors,std::move(access),weapons,abilities,
        load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),effects);
    for(size_t i=0;i<2;++i){
        auto& actor=actors[i];
        CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},actor.id}));
        auto& t=actor.state.body().timeline;
        CHECK(t.active()&&t.duration()>motion_step_s);
        // 最后一个固定步必须先完成碰撞和效果提交，再收招。
        t.advance(t.duration()-motion_step_s);
        actor.control->actions_.push_back({NAUTILUS_INTERACT,0,{},actor.id});
        actor.status.hit_stun_cooldown=.1;
    }
    for(size_t i=2;i<4;++i){
        actors[i].control->actions_.push_back({NAUTILUS_INTERACT,0,{},actors[i].id});
        actors[i].status.hit_stun_cooldown=.1;
    }
    ActorSimulation simulation;
    const ActorSimulationPorts ports{
        {&probe,
            [](void* u,ActorRuntime& a,double dt){
                CHECK(dt==motion_step_s);
                static_cast<Probe*>(u)->record("facts",a.id);
                return ActorMotionFacts{6.,0,true};
            },
            [](void*,Pose,double speed){return speed;},
            [](void* u,ActorRuntime& a,Vec3,double dt){
                CHECK(dt==motion_step_s);
                static_cast<Probe*>(u)->record("motion",a.id);
            },
            nullptr
        },
        {&probe,
            [](void* u,ActorRuntime& a,const AbilityExecution& active,double dt,double speed){
                CHECK(dt==motion_step_s&&speed>0);
                CHECK(active.is_weapon());
                static_cast<Probe*>(u)->record("prepare",a.id);
                return false;
            },
            [](void* u,ActorRuntime& a,const AbilityTick& tick,bool approaching){
                CHECK(!approaching);
                CHECK(a.state.body().timeline.active()&&a.state.body().timeline.complete());
                CHECK(tick.serial==a.state.body().timeline.serial());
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
            CHECK(p.actors[0].state.body().timeline.complete()&&p.actors[1].state.body().timeline.complete());
            p.record("world");
        }
    };
    simulation.step(std::span<ActorRuntime>(actors.begin(),actors.end()),actions,ports);
    const std::vector<std::string> expected{"input2","input1","refresh","facts1","motion1","facts2","motion2",
        "prepare2","commit2","prepare1","commit1","after","world"};
    CHECK(probe.events==expected);
    for(size_t i=0;i<2;++i){
        CHECK(!actors[i].state.body().timeline.active());
        CHECK(std::abs(actors[i].status.hit_stun_cooldown-.08)<1e-9);
    }
    for(size_t i=2;i<4;++i){
        CHECK(actors[i].control->actions_.size()==1);
        CHECK(actors[i].status.hit_stun_cooldown==.1);
    }
    // 单角色使用同一入口，不依赖多角色排序或服务端屏障。
    probe.events.clear();
    auto& actor=actors[0];
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},actor.id}));
    auto& timeline=actor.state.body().timeline;
    timeline.advance(timeline.duration()-motion_step_s);
    const ActorSimulationPorts one{ports.motion,ports.ability};
    simulation.step(std::span<ActorRuntime>(&actor,1),actions,one);
    const std::vector<std::string> expected_one{"facts1","motion1","prepare1","commit1"};
    CHECK(probe.events==expected_one&&!timeline.active());
    std::cout<<"shared actor simulation barriers and single actor step OK\n";
}
