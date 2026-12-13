#include "../../local_game.hpp"
#include "nautilus/business/civilization/npc.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::civilization::npc;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const Order work{Duty::work,1,2,3,1,1,1,130,1},guard{Duty::reinforcement,1,0,11,3,2,4},boss{Duty::boss,1,2};
    const auto point=Pose{}.p;
    CHECK(choose_intent(work,point,&point,80,true,4).behavior==Behavior::work);
    CHECK(choose_intent(guard,point,nullptr,80,false,4).behavior==Behavior::idle);
    CHECK(choose_intent(guard,point,&point,80,false,4).behavior==Behavior::guard);
    CHECK(choose_intent(guard,point,&point,80,true,4).behavior==Behavior::engage);
    CHECK(Order::restore(guard.save())==guard);

    PlanetGeneration generation;
    generation.actors="[]";
    LocalGame game(argv[1],42,11,1,1,generation);
    const auto before=game->actor_count();
    auto bad=guard;bad.count=65;
    CHECK(!game->issue_npc_order(bad)&&game->actor_count()==before);
    CHECK(game->issue_npc_order(work)&&game->issue_npc_order(work)&&game->actor_count()==before+1);
    const auto start=game->capture_planet(0).spawns.front().pose.p;
    for(int i=0;i<10;++i)game.update(20);
    CHECK(angular(start,game->capture_planet(10).spawns.front().pose.p)>1e-6);
    CHECK(game->issue_npc_order(guard)&&game->issue_npc_order(boss)&&game->issue_npc_order(guard));
    CHECK(game->npc_orders().size()==3&&game->actor_count()==before+5);
    const auto assigned=game->capture_planet(10);
    for(int i=0;i<10;++i)game.update(20);
    const auto moved=game->capture_planet(20);
    CHECK(assigned.spawns.size()==5&&moved.spawns.size()==5);
    CHECK(angular(assigned.spawns[1].pose.p,moved.spawns[1].pose.p)>1e-6);
    CHECK(angular(assigned.spawns.back().pose.p,moved.spawns.back().pose.p)>1e-6);
    auto conflict=guard;conflict.target=12;
    CHECK(!game->issue_npc_order(conflict)&&!game->recall_npc_order(conflict));
    const auto officers=game->npc_entities(guard);
    CHECK(officers.size()==3&&!game->remove_actor(officers.front()));
    CHECK(game->recall_npc_order(guard)&&game->npc_entities(guard).empty());
    CHECK(game->actor_count()==before+2&&game->npc_entities(boss).size()==1);
    CHECK(game->recall_npc_order(work)&&game->recall_npc_order(boss)&&game->npc_orders().empty());

    // 无玩家的实例也可接警。休眠和重启均保持同一组实体，重投指令不重复生成。
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42)&&host.create_planet({7,42,1})&&host.place_planet(7,{1}));
    CHECK(host.define_scene({1})&&host.create_instance(1,1,SurfaceInstanceData{generation,{}}));
    CHECK(host.mount_instance(1,{1,7})&&host.activate_instance({1,1}));
    auto almost_full=YAML::Load(host.save());
    CHECK(host.surface_scene(1).issue_npc_order(guard));
    const auto ids=host.surface_scene(1).npc_entities(guard);
    CHECK(ids.size()==3&&host.deactivate_instance(1)&&host.activate_instance({1,1}));
    CHECK(host.surface_scene(1).npc_entities(guard)==ids);
    auto loaded=GameHost::restore(argv[1],host.save(),false);
    CHECK(loaded->activate_instance({1,1})&&loaded->surface_scene(1).issue_npc_order(guard));
    CHECK(loaded->surface_scene(1).npc_entities(guard)==ids&&loaded->surface_scene(1).actor_count()==3);

    // 仅剩一个可分配编号，第二名治安员失败时撤销第一人的登记、碰撞和出生记录。
    almost_full["next_entity_id"]=EntityRegistry::limit;
    auto full=GameHost::restore(argv[1],YAML::Dump(almost_full),false);
    CHECK(full->activate_instance({1,1}));
    auto& scene=full->surface_scene(1);
    CHECK(!scene.issue_npc_order(guard)&&scene.actor_count()==0&&scene.npc_orders().empty());
    CHECK(!full->entity(EntityRegistry::limit)&&!scene.cells().find(EntityRegistry::limit));
    CHECK(YAML::Load(full->save())["next_entity_id"].as<uint64_t>()==EntityRegistry::limit+1);
}
