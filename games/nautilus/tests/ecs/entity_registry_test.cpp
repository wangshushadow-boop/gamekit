#include "nautilus/ecs/world/entities.hpp"
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <thread>

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

using namespace nautilus;

namespace {
template<class Exception> bool rejects(auto operation){
    try{operation();}
    catch(const Exception&){return true;}
    return false;
}

PlanetProgress surface(){
    PlanetProgress state;
    std::iota(state.resource_ids.begin(),state.resource_ids.end(),EntityId{1});
    state.bushes.push_back({{},0,21});
    state.buildings.push_back({{},{},22,1,0});
    auto& actor=state.spawns.emplace_back();
    actor.id=23;
    actor.kind=EntityKind::npc;
    actor.definition_id="merchant";
    // 已拆除的建筑只保留历史引用，不登记为活动实体。
    state.production_history.emplace_back().building_id=24;
    return state;
}

void check_surface_restore(){
    EntityRegistry registry(30);
    CHECK(registry.restore(27,EntityKind::drop,2));
    auto state=surface();
    const auto reject=[&](auto corrupt){
        auto copy=state;
        corrupt(copy);
        CHECK(!registry.restore_surface(1,copy));
        for(EntityId id=1;id<=24;++id)CHECK(!registry.lookup(id));
        CHECK(registry.lookup(27)==(EntityRecord{EntityKind::drop,2}));
        CHECK(registry.next()==30);
    };
    reject([](auto& p){p.buildings.front().id=p.bushes.front().id;});
    reject([](auto& p){p.spawns.front().id=27;});
    reject([](auto& p){p.spawns.front().kind=EntityKind::character;});
    reject([](auto& p){p.resource_ids.back()=0;});
    reject([](auto& p){p.bushes.clear();});
    reject([](auto& p){p.production_history.front().building_id=0;});
    reject([](auto& p){p.production_history.front().building_id=30;});
    CHECK(!registry.restore_surface(0,state));
    CHECK(registry.restore_surface(1,state));
    CHECK(registry.lookup(23)==(EntityRecord{EntityKind::npc,1}));
    CHECK(!registry.lookup(24));
    CHECK(!registry.restore_surface(2,state));
    registry.destroy_instance(1);
    CHECK(!registry.restore_surface(1,state));
    CHECK(!registry.restore(23,EntityKind::animal,2));
    CHECK(registry.lookup(27));
}

void check_lifetime(){
    EntityRegistry registry(30);
    CHECK(!registry.restore(0,EntityKind::character,0));
    CHECK(!registry.restore(1,EntityKind::drop,0));
    CHECK(registry.restore(1,EntityKind::character,0));
    CHECK(registry.transfer(1,{EntityKind::character,0},2));
    CHECK(!registry.transfer(1,{EntityKind::character,0},3));
    CHECK(!registry.retire(1,{EntityKind::drop,2}));
    CHECK(registry.retire(1,{EntityKind::character,2}));
    CHECK(!registry.restore(1,EntityKind::character,0));
    CHECK(registry.restore(2,EntityKind::drop,1));
    CHECK(!registry.transfer(2,{EntityKind::drop,1},0));
    CHECK(registry.transfer(2,{EntityKind::drop,1},2));
    CHECK(registry.create(EntityKind::npc,1)==30);
    CHECK(!registry.transfer(30,{EntityKind::npc,1},2));
    registry.destroy_instance(1);
    CHECK(!registry.restore(30,EntityKind::npc,1));
    CHECK(registry.lookup(2)==(EntityRecord{EntityKind::drop,2}));
    registry.finish_restore();
    CHECK(!registry.restore(3,EntityKind::npc,1));
    CHECK(registry.create(EntityKind::npc,1)==31);
    const auto one=registry.create(EntityKind::character,1),two=registry.create(EntityKind::character,1);
    CHECK(!registry.transfer_group(std::array{one,one},1,2));
    CHECK(!registry.transfer_group(std::array{one,two,EntityId{31}},1,2));
    CHECK(registry.lookup(one)->instance_id==1&&registry.lookup(two)->instance_id==1);
    CHECK(registry.transfer_group(std::array{one,two},1,2));
    CHECK(!registry.transfer_group(std::array{one,two},1,3));
    CHECK(registry.lookup(one)->instance_id==2&&registry.lookup(two)->instance_id==2);
}

void check_candidate(){
    auto registry=std::make_shared<EntityRegistry>(30);
    const auto saved=surface();
    CHECK(registry->restore_surface(1,saved));
    registry->finish_restore();
    {
        SceneEntities candidate(registry,1,&saved);
        CHECK(candidate.initial_bush()==21&&candidate.resource(0)==1);
        CHECK(candidate.spawn(EntityKind::animal)==30);
        CHECK(!registry->lookup(30));
        CHECK(rejects<std::runtime_error>([&]{candidate.publish();}));
        CHECK(rejects<std::logic_error>([&]{candidate.retire(21,EntityKind::bush);}));
    }
    CHECK(!registry->lookup(30)&&registry->lookup(21));
    {
        SceneEntities wrong_owner(registry,2,&saved);
        CHECK(wrong_owner.restored_actor(EntityKind::npc,"merchant")->id==23);
        CHECK(rejects<std::runtime_error>([&]{wrong_owner.publish();}));
        CHECK(registry->lookup(23)==(EntityRecord{EntityKind::npc,1}));
    }
    SceneEntities scene(registry,1,&saved);
    CHECK(scene.restored_actor(EntityKind::npc,"merchant")->id==23);
    auto shared=scene;
    {
        SceneEntities::Reservation cancelled(shared,EntityKind::building);
        CHECK(cancelled.id()==31);
    }
    CHECK(scene.spawn(EntityKind::animal)==32);
    shared.publish();
    CHECK(!scene.restoring()&&!registry->lookup(31));
    CHECK(registry->lookup(32)==(EntityRecord{EntityKind::animal,1}));
    SceneEntities other(registry,2,nullptr);
    other.publish();
    CHECK(rejects<std::logic_error>([&]{other.retire(32,EntityKind::animal);}));
    const auto drop=registry->create(EntityKind::drop,1);
    CHECK(rejects<std::logic_error>([&]{scene.retire(drop,EntityKind::drop);}));
    CHECK(registry->lookup(drop));
    scene.retire(32,EntityKind::animal);
    CHECK(scene.spawn(EntityKind::animal)>drop);
    CHECK(!registry->lookup(32));
    const auto cancelled_id=registry->next();
    {
        SceneEntities::Reservation cancelled(scene,EntityKind::building);
        CHECK(registry->lookup(cancelled_id));
    }
    CHECK(!registry->lookup(cancelled_id));
    SceneEntities stale(registry,1,&saved);
    CHECK(stale.restored_actor(EntityKind::npc,"merchant")->id==23);
    const auto pending=stale.spawn(EntityKind::animal);
    scene.retire(23,EntityKind::npc);
    CHECK(rejects<std::runtime_error>([&]{stale.publish();}));
    CHECK(!registry->lookup(23)&&!registry->lookup(pending));
}

void check_concurrent_restore(){
    EntityRegistry registry(30);
    const auto state=surface();
    bool first=false,second=false;
    std::thread a([&]{first=registry.restore_surface(1,state);});
    std::thread b([&]{second=registry.restore_surface(2,state);});
    a.join();
    b.join();
    CHECK(first!=second);
    const uint64_t owner=first?1:2;
    for(auto id:state.resource_ids)CHECK(registry.lookup(id)==(EntityRecord{EntityKind::resource,owner}));
    CHECK(registry.lookup(23)==(EntityRecord{EntityKind::npc,owner}));

    // 读档结束和恢复整批地表只能有一个先完成，不能出现半批登记。
    EntityRegistry closing(30);
    bool restored=false;
    std::thread worker([&]{restored=closing.restore_surface(1,state);});
    closing.finish_restore();
    worker.join();
    for(auto id:state.resource_ids)CHECK(closing.lookup(id).has_value()==restored);
    CHECK(closing.lookup(23).has_value()==restored);
    CHECK(!closing.restore(26,EntityKind::npc,1));
}
}

int main(){
    check_surface_restore();
    check_lifetime();
    check_candidate();
    check_concurrent_restore();
}
