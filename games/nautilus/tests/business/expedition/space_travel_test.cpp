#include "nautilus/business/expedition/space_travel.hpp"
#include "nautilus/business/simulation/scene_travel.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::expedition;
namespace scene=nautilus::business::simulation::scene_travel;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char**){
    CHECK(argc==2);
    WorldDirectory directory;
    const InstanceAddress port{1,10},relay{1,20},target{1,30};
    CHECK(directory.add(UniverseRecord{1,123})&&directory.add(SceneDefinition{1,SceneKind::space,true}));
    for(auto a:{port,relay,target}){
        CHECK(directory.add(InstanceRecord{a.instance_id,1,{}})&&directory.mount(a.instance_id,{1,0}));
    }
    const auto chart=directory.revision();
    vehicles::Service fleet;
    CHECK(fleet.create(1,port,2,{71,72})&&fleet.create(2,port,1));
    const vehicles::Eligibility pilot{port,true,true};
    const std::array crew{InstanceBinding{port,1,11,101,1},InstanceBinding{port,2,12,102,2}};
    scene::OnlineBindings online;
    for(const auto& b:crew){
        CHECK(directory.add(CharacterRecord{b.character_id,b.character_id}));
        online.emplace(b.player_id,b);
        auto seat=fleet.plan_board(1,b.session-1,b.character_id,pilot);
        CHECK(seat&&fleet.commit(*seat,pilot));
    }
    const auto rival=fleet.plan_board(2,0,103,pilot);
    CHECK(rival&&fleet.commit(*rival,pilot));
    const auto manifest=*fleet.view(1);
    space_travel::Service routes;
    CHECK(!routes.set_route(1,port,target,-1,5)&&!routes.set_route(1,port,target,1,101));
    CHECK(!routes.set_route(1,port,{2,10},1,1)&&!routes.set_route(1,port,port,1,1));
    CHECK(routes.set_route(1,port,target,2,95,true,true));
    CHECK(routes.set_route(2,port,relay,4,20)&&routes.set_route(3,relay,target,3,10));
    CHECK(routes.references(relay)&&!routes.plan_voyage(directory,manifest,target,0,chart));
    const auto direct=routes.plan_voyage(directory,manifest,target,8,chart);
    CHECK(direct&&direct->cost==2&&direct->risk==95&&direct->itinerary.front().wormhole);
    CHECK(routes.set_route(1,port,target,2,95,false,true)&&!routes.commit(directory,manifest,*direct,2));
    auto plan=routes.plan_voyage(directory,manifest,target,8,chart);
    CHECK(plan&&plan->cost==7&&plan->risk==20&&plan->itinerary.size()==2&&plan->itinerary.front().to==relay);
    CHECK(directory.add(SceneDefinition{2,SceneKind::space,true}));
    CHECK(!routes.commit(directory,manifest,*plan,2)&&!routes.plan_voyage(directory,manifest,target,8,chart));
    plan=routes.plan_voyage(directory,manifest,target,8,directory.revision());
    CHECK(plan);
    auto tampered=*plan;
    tampered.cost=0;
    CHECK(!routes.commit(directory,manifest,tampered,2));
    auto changed=fleet;
    CHECK(changed.leave(1,102)&&!routes.commit(directory,*changed.view(1),*plan,2));

    // 货舱或乘员安置失败，重试时仍可到同一泊位。
    const auto before=YAML::Dump(routes.save());
    CHECK(!routes.commit(directory,manifest,*plan,1));
    auto candidate=routes;
    CHECK(candidate.commit(directory,manifest,*plan,2));
    CHECK(!scene::plan_transfer(directory,online,crew,{target,1,false},true,{}));
    CHECK(fleet.view(1)==manifest&&YAML::Dump(routes.save())==before);
    const auto competing=routes.plan_voyage(directory,*fleet.view(2),target,8,directory.revision());
    CHECK(competing&&scene::plan_transfer(directory,online,crew,{target,2,false},true,{}));
    CHECK(routes.commit(directory,manifest,*plan,2)&&fleet.transfer(manifest,target));
    CHECK(!routes.commit(directory,*fleet.view(2),*competing,0)&&!routes.commit(directory,*fleet.view(1),*plan,2));
    CHECK(fleet.view(1)->cargo==manifest.cargo&&fleet.view(1)->seats==manifest.seats);
    CHECK(routes.valid_for(directory,fleet)&&!routes.valid_for(directory,changed));

    const auto saved=YAML::Dump(routes.save());
    space_travel::Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.valid_for(directory,fleet));
    CHECK(!restored.plan_voyage(directory,*fleet.view(2),target,8,directory.revision()));
    auto damaged=YAML::Load(saved);
    damaged["routes"][0]["risk"]=101;
    CHECK(!restored.restore(damaged));
    damaged=YAML::Load(saved);
    damaged["berths"].push_back(YAML::Clone(damaged["berths"][0]));
    CHECK(!restored.restore(damaged)&&YAML::Dump(restored.save())==saved);
    CHECK(restored.set_route(4,target,port,1,1));
    auto back=restored.plan_voyage(directory,*fleet.view(1),port,8,directory.revision());
    CHECK(back&&restored.commit(directory,*fleet.view(1),*back,2)&&fleet.transfer(back->ship,port));
    CHECK(restored.plan_voyage(directory,*fleet.view(2),target,8,directory.revision()));
    CHECK(restored.remove_route(2)&&restored.remove_route(3)&&!restored.references(relay));
    CHECK(!restored.plan_voyage(directory,*fleet.view(2),target,8,directory.revision()));
}
