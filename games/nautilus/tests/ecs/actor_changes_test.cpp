#include "nautilus/ecs/world/actor_changes.hpp"
#include <cstdlib>
#include <iostream>
#include <utility>
#include <vector>

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

namespace {
static_assert(!std::is_move_constructible_v<decltype(ActorRuntime::control)>);
static_assert(!std::is_move_assignable_v<decltype(ActorRuntime::combat)>);
static_assert(std::same_as<decltype(std::declval<const ActorRuntime&>().control.get()),const ActorInputState*>);

void membership_guards(){
    ActorWorld source;
    CHECK(source.append(ActorRuntime(1)));
    ActorWorld world(std::move(source));
    ActorChanges stale(world);
    stale.add_input(1);
    world.each<MotionState>([](ActorRuntime& actor,MotionState&){
        try{actor.ensure_ability();CHECK(false);}catch(const std::logic_error&){}
        CHECK(!actor.combat);
    });
    world[0].ensure_ability();
    CHECK(!stale.flush()&&!world[0].control&&world[0].combat);
}

void deferred_membership(){
    ActorWorld world;
    CHECK(world.append(ActorRuntime(10)));
    CHECK(world.append(ActorRuntime(20)));
    world[0].ensure_input();
    world[1].ensure_input();
    ActorChanges changes(world);
    std::vector<ActorId> seen;
    world.each<ActorInputState>([&](ActorRuntime& actor,ActorInputState&){
        seen.push_back(actor.id);
        if(actor.id==10){
            changes.retire(10);
            changes.remove_input(20);
            changes.add_ability(20);
            ActorRuntime newcomer(30);
            newcomer.ensure_input();
            changes.create(std::move(newcomer),{.input=true});
        }
        CHECK(!changes.flush());
        CHECK(world.size()==2&&world.find(10)&&!world.find(30));
        CHECK(!world.component<AbilityRuntime>(20));
    });
    CHECK(seen==std::vector<ActorId>({10,20}));
    CHECK(changes.flush());
    CHECK(world.size()==2&&!world.find(10)&&world.index_of(20)==0);
    CHECK(world.component<AbilityRuntime>(20)&&!world.component<ActorInputState>(20));
    CHECK(world.component<ActorInputState>(30));
    changes.add_input(20);
    changes.remove_ability(20);
    CHECK(changes.flush());
    CHECK(world.component<ActorInputState>(20)&&!world.component<AbilityRuntime>(20));
}

void invalid_batches(){
    ActorWorld world;
    CHECK(world.append(ActorRuntime(1)));
    CHECK(world.append(ActorRuntime(2,{ControllerKind::player,7,8})));
    const auto revision=world.revision();
    auto reject=[&](auto enqueue){
        ActorChanges changes(world);
        changes.add_input(1);
        changes.create(ActorRuntime(3));
        enqueue(changes);
        CHECK(!changes.flush());
        CHECK(world.size()==2&&world.find(1)&&world.find(2));
        CHECK(!world.component<ActorInputState>(1)&&world.revision()==revision);
    };
    reject([](auto& c){c.create(ActorRuntime(4),{.ability=true});});
    reject([](auto& c){c.create(ActorRuntime(0));});
    reject([](auto& c){c.create(ActorRuntime(2));});
    reject([](auto& c){c.create(ActorRuntime(3));});
    reject([](auto& c){c.create(ActorRuntime(4,{ControllerKind::player,7,9}));});
    reject([](auto& c){c.create(ActorRuntime(4,{ControllerKind::player,0,9}));});
    reject([](auto& c){
        c.create(ActorRuntime(4,{ControllerKind::player,4,9}));
        c.create(ActorRuntime(5,{ControllerKind::player,5,9}));
    });
    reject([](auto& c){c.retire(1);});
    reject([](auto& c){c.retire(2);c.retire(2);});
    reject([](auto& c){c.retire(99);});
    reject([](auto& c){c.remove_input(1);});
    reject([](auto& c){c.remove_ability(2);});
    reject([](auto& c){c.add_ability(3);});
}

void stale_batches(){
    ActorWorld world;
    CHECK(world.append(ActorRuntime(1)));
    ActorChanges pending(world),other(world);
    pending.retire(1);
    other.add_input(1);
    CHECK(other.flush());
    CHECK(!pending.flush()&&world.component<ActorInputState>(1));
    ActorChanges stale(world);
    stale.add_ability(1);
    CHECK(world.replace(0,ActorRuntime(1)));
    CHECK(!stale.flush()&&!world.component<AbilityRuntime>(1));
}

void respawns(){
    ActorWorld world;
    CHECK(world.append(ActorRuntime(40)));
    CHECK(world.append(ActorRuntime(20)));
    ActorRespawns queue(world);
    std::vector<ActorId> ids;
    auto respawn=[&](ActorId id){
        ids.push_back(id);
        CHECK(world.replace(world.index_of(id).value(),ActorRuntime(id+1)));
    };
    world.each([&](ActorRuntime& actor){
        queue.request(actor.id);
        queue.request(actor.id);
        CHECK(!queue.flush(respawn)&&ids.empty());
    });
    CHECK(queue.flush(respawn)&&queue.flush(respawn));
    CHECK(ids==std::vector<ActorId>({20,40}));
    CHECK(!world.find(40)&&!world.find(20));
    queue.request(21);
    queue.request(99);
    CHECK(!queue.flush(respawn)&&ids.size()==2);
    queue.clear();
    queue.request(41);
    CHECK(world.replace(0,ActorRuntime(41)));
    CHECK(!queue.flush(respawn)&&ids.size()==2);
}
}

int main(){
    membership_guards();
    deferred_membership();
    invalid_batches();
    stale_batches();
    respawns();
}
