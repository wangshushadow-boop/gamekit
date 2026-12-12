#include "nautilus/ecs/world/actor_world.hpp"
#include <concepts>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

namespace {
void component_queries(){
    CharacterState character;
    ActorWorld world;
    CHECK(world.append(ActorRuntime(30,{ControllerKind::ai})));
    CHECK(world.append(ActorRuntime(10)));
    CHECK(world.append(ActorRuntime(20,{ControllerKind::ai})));
    world[0].ensure_input();
    world[1].ensure_ability();
    world[2].ensure_input();
    world[2].ensure_ability();
    world[2].character=&character;
    CHECK(!world.component<MotionState>(99));
    CHECK(!world.component<CharacterState>(30));
    CHECK(!world.component<AbilityRuntime>(30));
    CHECK(!world.component<ActorInputState>(10));

    std::vector<ActorId> ids;
    world.each([&](ActorRuntime& actor){ids.push_back(actor.id);});
    CHECK(ids==std::vector<ActorId>({30,10,20}));
    ids.clear();
    world.each_indexed<ActorInputState,AbilityRuntime>(
        [&](std::size_t index,ActorRuntime& actor,ActorInputState& input,AbilityRuntime& ability){
            CHECK(index==2 && &actor==&world[index]);
            CHECK(&input==actor.control.get() && &ability==actor.combat.get());
            ids.push_back(actor.id);
            ability.melee_target_=30;
        });
    CHECK(ids==std::vector<ActorId>({20}));
    CHECK(world.component<AbilityRuntime>(20)->melee_target_==30);
    CHECK(!world.component<AbilityRuntime>(10)->melee_target_);

    // 指定槽位和全量查询必须按相同规则过滤可选组件。
    ids.clear();
    auto collect=[&](std::size_t index,ActorRuntime& actor,ActorInputState&,AbilityRuntime&){
        CHECK(index==2);
        ids.push_back(actor.id);
    };
    world.visit_at<ActorInputState,AbilityRuntime>(0,collect);
    world.visit_at<ActorInputState,AbilityRuntime>(2,collect);
    CHECK(ids==std::vector<ActorId>({20}));
    try{
        world.visit_at<ActorInputState,AbilityRuntime>(world.size(),collect);
        CHECK(false);
    }catch(const std::out_of_range&){}

    const auto& view=std::as_const(world);
    static_assert(std::same_as<decltype(view.component<AbilityRuntime>(20)),const AbilityRuntime*>);
    ids.clear();
    view.each<CharacterState,ActorInputState,AbilityRuntime>([&](auto& actor,auto& data,auto& input,auto& ability){
        static_assert(std::same_as<decltype(actor),const ActorRuntime&>);
        static_assert(std::same_as<decltype(data),const CharacterState&>);
        static_assert(std::same_as<decltype(input),const ActorInputState&>);
        static_assert(std::same_as<decltype(ability),const AbilityRuntime&>);
        CHECK(&data==&character&&ability.melee_target_==30);
        ids.push_back(actor.id);
    });
    CHECK(ids==std::vector<ActorId>({20}));
    ids.clear();
    view.each_indexed<MotionState,ScheduleState,ReactionState,ActionState>(
        [&](std::size_t index,const ActorRuntime& actor,const MotionState& motion,const ScheduleState& schedule,
            const ReactionState& reaction,const ActionState& action){
            CHECK(index==ids.size() && &motion==static_cast<const MotionState*>(&actor));
            CHECK(&schedule==&actor.schedule && &reaction==&actor.reaction && &action==&actor.action);
            ids.push_back(actor.id);
        });
    CHECK(ids==std::vector<ActorId>({30,10,20}));
}

void controller_changes(){
    ActorWorld world,other;
    CHECK(world.append(ActorRuntime(7,{ControllerKind::ai})));
    CHECK(other.append(ActorRuntime(7,{ControllerKind::ai})));
    world.each<AIState>([](ActorRuntime&,AIState& ai){ai.target_id=42;});
    CHECK(world.component<AIState>(7)->target_id==42);
    CHECK(other.component<AIState>(7)->target_id==0);
    world[0].ensure_input();
    CHECK(world.acquire(7,1,2));
    CHECK(!world.component<AIState>(7));
    CHECK(world.component<ActorInputState>(7));
    world.each<AIState>([](ActorRuntime&,AIState&){CHECK(false);});
    CHECK(world.release(7,2,ControllerKind::none));
    CHECK(!world.component<AIState>(7));
    CHECK(world.assign(7,ControllerKind::ai));
    CHECK(world.component<AIState>(7)->target_id==42);
    unsigned matches=0;
    const auto& view=std::as_const(world);
    auto count=[&](const ActorRuntime&,const AIState&,const ActorInputState&){++matches;};
    view.each<AIState,ActorInputState>(count);
    CHECK(matches==1);
    world[0].control.reset();
    view.each<AIState,ActorInputState>(count);
    CHECK(matches==1&&view.component<AIState>(7));
}

void lifecycle(){
    ActorWorld world;
    CHECK(world.append(ActorRuntime(1,{ControllerKind::ai})));
    world[0].ensure_ability();
    CHECK(world.insert(0,ActorRuntime(2)));
    CHECK(world.index_of(1)==1&&world.component<AbilityRuntime>(1));
    CHECK(world.erase(2));
    CHECK(world.index_of(1)==0&&!world.component<MotionState>(2));
    CHECK(world.append(ActorRuntime(3,{ControllerKind::ai})));
    std::vector<ActorId> visited;
    world.each_indexed<AIState>([&](std::size_t index,ActorRuntime& actor,AIState&){
        visited.push_back(actor.id);
        // 原位重生后，旧行及其组件的借用立即结束。
        if(actor.id==1)CHECK(world.replace(index,ActorRuntime(4,{ControllerKind::ai})));
    });
    CHECK(visited==std::vector<ActorId>({1,3}));
    CHECK(!world.component<AIState>(1)&&!world.component<AbilityRuntime>(1));
    CHECK(world.index_of(4)==0&&world.component<AIState>(4)&&!world.component<AbilityRuntime>(4));
    CHECK(world.index_of(3)==1);
}
}

int main(){
    component_queries();
    controller_changes();
    lifecycle();
}
