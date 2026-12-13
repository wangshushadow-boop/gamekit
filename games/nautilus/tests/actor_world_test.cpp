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
static_assert(!std::derived_from<ActorWorld,gamekit::actor::Registry<ActorRuntime>>);

void required_components(){
    CharacterState character;
    ActorWorld world;
    const auto revision=world.revision();
    ActorRuntime candidate(12);
    constexpr ActorRequirements required{.input=true,.ability=true,.character=true};
    CHECK(!world.append(std::move(candidate),{.input=true}));
    candidate.ensure_input();
    CHECK(!world.insert(0,std::move(candidate),{.ability=true}));
    candidate.ensure_ability();
    CHECK(!world.append(std::move(candidate),required));
    CHECK(world.size()==0&&!world.find(12)&&world.revision()==revision);
    CHECK(candidate.control&&candidate.combat);
    ActorRuntime resident(12,{},&character);
    resident.ensure_input();
    resident.ensure_ability();
    CHECK(ActorWorld::satisfies(resident,required));
    CHECK(world.append(std::move(resident),required));
    CHECK(world.revision()>revision&&world.component<CharacterState>(12)==&character);
    const auto published=world.revision();
    CHECK(!world.replace(0,ActorRuntime(13),required));
    CHECK(world.find(12)&&!world.find(13)&&world.revision()==published);
}

void component_queries(){
    CharacterState character;
    ActorWorld world;
    ActorRuntime input_only(30,{ControllerKind::ai}),ability_only(10),resident(20,{ControllerKind::ai},&character);
    input_only.ensure_input();
    ability_only.ensure_ability();
    resident.ensure_input();
    resident.ensure_ability();
    CHECK(world.append(std::move(input_only)));
    CHECK(world.append(std::move(ability_only)));
    CHECK(world.append(std::move(resident)));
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
    ActorRuntime actor(7,{ControllerKind::ai});
    actor.ensure_input();
    CHECK(world.append(std::move(actor),{.input=true}));
    CHECK(other.append(ActorRuntime(7,{ControllerKind::ai})));
    world.each<AIState>([](ActorRuntime&,AIState& ai){ai.target_id=42;});
    CHECK(world.component<AIState>(7)->target_id==42);
    CHECK(other.component<AIState>(7)->target_id==0);
    auto revision=world.revision();
    CHECK(world.acquire(7,1,2));
    CHECK(world.revision()>revision);
    revision=world.revision();
    CHECK(!world.component<AIState>(7));
    CHECK(world.component<ActorInputState>(7));
    world.each<AIState>([](ActorRuntime&,AIState&){CHECK(false);});
    CHECK(world.release(7,2,ControllerKind::none));
    CHECK(world.revision()>revision);
    revision=world.revision();
    CHECK(!world.component<AIState>(7));
    CHECK(world.assign(7,ControllerKind::ai));
    CHECK(world.revision()>revision);
    revision=world.revision();
    CHECK(world.assign(7,ControllerKind::ai)&&world.revision()==revision);
    CHECK(!world.release(7,2,ControllerKind::none)&&world.revision()==revision);
    CHECK(world.component<AIState>(7)->target_id==42);
    unsigned matches=0;
    const auto& view=std::as_const(world);
    auto count=[&](const ActorRuntime&,const AIState&,const ActorInputState&){++matches;};
    view.each<AIState,ActorInputState>(count);
    CHECK(matches==1);
    CHECK(world.replace(0,ActorRuntime(7,{ControllerKind::ai})));
    view.each<AIState,ActorInputState>(count);
    CHECK(matches==1&&view.component<AIState>(7));
}

void protected_queries(){
    ActorWorld world,other;
    CHECK(world.append(ActorRuntime(1,{ControllerKind::ai})));
    CHECK(world.append(ActorRuntime(2,{ControllerKind::player,3,4})));
    const auto& view=std::as_const(world);
    const auto revision=world.revision();
    ActorWorld::Snapshot rows;
    rows.emplace_back(7);
    view.each<AIState>([&](const ActorRuntime&,const AIState&){
        CHECK(world.structure_locked());
        CHECK(!world.append(ActorRuntime(5)));
        CHECK(!world.insert(0,ActorRuntime(5)));
        CHECK(!world.erase(1));
        CHECK(!world.replace(0,ActorRuntime(5)));
        CHECK(!world.restore(std::move(rows))&&rows.size()==1);
        CHECK(!world.assign(1,ControllerKind::none));
        CHECK(!world.acquire(1,8,9));
        CHECK(!world.release(2,4,ControllerKind::none));
        CHECK(other.append(ActorRuntime(6)));
        try{world=std::move(other);CHECK(false);}catch(const std::logic_error&){}
        try{other=std::move(world);CHECK(false);}catch(const std::logic_error&){}
        CHECK(other.find(6));
        view.each_indexed([&](std::size_t index,const ActorRuntime& actor){
            view.visit_at<MotionState>(index,[&](std::size_t i,auto& row,auto& motion){
                static_assert(std::same_as<decltype(row),const ActorRuntime&>);
                static_assert(std::same_as<decltype(motion),const MotionState&>);
                CHECK(index==i && &row==&actor && !world.erase(row.id));
            });
            CHECK(world.structure_locked());
        });
        CHECK(world.structure_locked());
    });
    CHECK(!world.structure_locked()&&world.revision()==revision);
    CHECK(world.size()==2&&world.component<AIState>(1)&&world.find_by_session(4)==world.find(2));

    try{
        world.visit_at(0,[&](std::size_t,ActorRuntime&){
            CHECK(world.structure_locked());
            world.each([](ActorRuntime&){throw std::runtime_error("query");});
        });
        CHECK(false);
    }catch(const std::runtime_error&){}
    CHECK(!world.structure_locked());
    {
        auto lock=world.lock_structure();
        view.each([](const ActorRuntime&){});
        CHECK(!world.erase(1));
    }
    CHECK(world.restore(std::move(rows)));
    CHECK(world.size()==1&&world.find(7)&&world.revision()>revision);
    const auto before=world.revision(),source=other.revision();
    world=std::move(other);
    CHECK(world.find(6)&&!world.find(7)&&world.revision()>before);
    CHECK(other.size()==0&&other.revision()>source);
}

void lifecycle(){
    ActorWorld world;
    ActorRuntime first(1,{ControllerKind::ai});
    first.ensure_ability();
    CHECK(world.append(std::move(first),{.ability=true}));
    CHECK(world.insert(0,ActorRuntime(2)));
    CHECK(world.index_of(1)==1&&world.component<AbilityRuntime>(1));
    CHECK(world.erase(2));
    CHECK(world.index_of(1)==0&&!world.component<MotionState>(2));
    CHECK(world.append(ActorRuntime(3,{ControllerKind::ai})));
    std::vector<ActorId> visited;
    world.each_indexed<AIState>([&](std::size_t index,ActorRuntime& actor,AIState&){
        visited.push_back(actor.id);
        if(actor.id==1)CHECK(!world.replace(index,ActorRuntime(4,{ControllerKind::ai})));
    });
    CHECK(visited==std::vector<ActorId>({1,3}));
    CHECK(world.component<AbilityRuntime>(1)&&!world.find(4));
    // 结束遍历后按旧编号重新定位，确认目标仍在再发布重生行。
    const auto slot=world.index_of(1);
    CHECK(slot&&world.replace(*slot,ActorRuntime(4,{ControllerKind::ai})));
    CHECK(!world.component<AIState>(1)&&!world.component<AbilityRuntime>(1));
    CHECK(world.index_of(4)==0&&world.component<AIState>(4)&&!world.component<AbilityRuntime>(4));
    CHECK(world.index_of(3)==1);
}
}

int main(){
    required_components();
    component_queries();
    controller_changes();
    protected_queries();
    lifecycle();
}
