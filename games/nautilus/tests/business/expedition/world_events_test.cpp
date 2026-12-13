#include "nautilus/business/expedition/world_events.hpp"
#include "nautilus/business/community/social.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/rules/organizations.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::expedition::world_events;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    WorldDirectory world;
    CHECK(world.add(UniverseRecord{1,1})&&world.add(SceneDefinition{1,SceneKind::surface,true}));
    for(uint64_t id=1;id<=4;++id)CHECK(world.add(PlayerRecord{id,std::to_string(id)}));
    OrganizationManager guilds(organization_rules(argv[1]));
    business::community::social::Service parties;
    for(uint64_t leader:{1,3}){
        CHECK(parties.create_party(world,leader)&&parties.invite(world,leader,leader+1));
        CHECK(parties.join(leader+1,leader));
    }
    Service service;
    constexpr Plan plan{7,1,42,100,10,5};
    for(uint64_t id:{10,11,12}){
        CHECK(world.add(PlanetRecord{id,1,1,id!=10})&&world.place_planet(id,{1}));
        if(id==11)CHECK(!service.schedule(world,plan));
        CHECK(world.add(InstanceRecord{id,1,SurfaceInstanceData{}})&&world.mount(id,{1,id}));
    }
    CHECK(!service.schedule(world,{7,1,42,1,UINT64_MAX,1}));
    CHECK(!service.schedule(world,{7,1,42,0,0,1}));
    const auto initial=service.schedule(world,plan);
    CHECK(initial&&initial->round==1&&initial->planet>=11&&initial->starts_at<=100);
    CHECK(Service{}.schedule(world,plan)==initial&&!service.schedule(world,plan));
    CHECK(initial->starts_at>0&&service.boss_tasks().empty());
    CHECK(!service.record_contribution(7,1,1,2,Kind::combat,5)&&!service.finish(7,1,Outcome::escaped));
    CHECK(service.advance(initial->starts_at)&&service.boss_tasks().at(0).phase==1);
    CHECK(service.record_contribution(7,1,1,2,Kind::research,2));
    CHECK(service.advance(initial->starts_at+20)&&!service.advance(initial->starts_at));
    CHECK(service.view(7,1)->phase==3&&service.references_planet(initial->planet));
    CHECK(parties.membership_view(2,guilds).party!=parties.membership_view(4,guilds).party);
    CHECK(service.record_contribution(7,1,1,2,Kind::combat,3));
    CHECK(service.record_contribution(7,1,1,4,Kind::combat,5));
    CHECK(service.record_contribution(7,1,1,1,Kind::healing,4));
    CHECK(parties.leave(2)&&parties.invite(world,3,2)&&parties.join(2,3));
    Service restored;
    CHECK(restored.restore(YAML::Load(YAML::Dump(service.save())))&&restored.valid_for(world));
    CHECK(restored.references(2)&&!restored.references(3)&&restored.view(7,1)==service.view(7,1));
    CHECK(!restored.record_contribution(7,1,1,2,Kind::combat,3));
    CHECK(!restored.record_contribution(7,1,1,2,Kind::combat,8));
    CHECK(!restored.record_contribution(7,1,2,2,Kind::rescue,UINT64_MAX));
    CHECK(!restored.record_contribution(7,1,2,2,Kind{},1));
    CHECK(restored.view(7,1)->credit.at(2)==5&&restored.winners(7,1).empty());
    CHECK(!restored.finish(7,1,Outcome::timeout)&&restored.finish(7,1,Outcome::defeated));
    CHECK(!restored.finish(7,1,Outcome::escaped)&&restored.boss_tasks().empty());
    CHECK(!restored.record_contribution(7,1,2,1,Kind::objective,1));
    const std::vector<uint64_t> winners{2,4};
    CHECK(restored.winners(7,1)==winners);
    uint64_t paid=0;
    auto deliver=[&](uint64_t reward){paid+=reward;return true;};
    CHECK(!restored.claim(7,1,1,deliver)&&!restored.claim(7,1,2,[](uint64_t){return false;}));
    CHECK(restored.claim(7,1,2,deliver)&&!restored.claim(7,1,2,deliver)&&paid==5);

    constexpr Plan immediate{7,1,42,0,5,1};
    CHECK(restored.schedule(world,immediate)->round==2);
    CHECK(restored.record_contribution(7,2,1,2,Kind::combat,3));
    CHECK(!restored.finish(7,1,Outcome::defeated)&&restored.finish(7,2,Outcome::escaped));
    const auto last=restored.schedule(world,immediate);
    CHECK(last&&last->round==3&&restored.advance(last->ends_at));
    CHECK(restored.advance(last->ends_at)&&!restored.finish(7,3,Outcome::defeated));
    const auto saved=YAML::Dump(restored.save());
    CHECK(service.restore(YAML::Load(saved))&&service.winners(7,1)==winners);
    CHECK(!service.latest(99)&&service.latest(7)==service.view(7,3));
    CHECK(!service.claim(7,1,2,deliver)&&service.claim(7,1,4,deliver)&&paid==10);
    CHECK(!service.claim(7,2,2,deliver)&&!service.claim(7,3,2,deliver));
    CHECK(service.restore(YAML::Load(saved)));
    CHECK(service.view(7,2)->outcome==Outcome::escaped&&service.winners(7,2).empty());
    CHECK(service.view(7,3)->outcome==Outcome::timeout&&service.winners(7,3).empty());
    auto bad=YAML::Load(saved);
    bad["rounds"][0]["claimed"].push_back(2);
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad["rounds"][0]["claimed"].push_back(1);
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad["rounds"][0]["facts"].push_back(bad["rounds"][0]["facts"][0]);
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad["rounds"][2]["outcome"]=1;
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad["rounds"][1]["round"]=1;
    CHECK(!service.restore(bad)&&YAML::Dump(service.save())==saved);
    CHECK(world.remove_player(4)&&!service.valid_for(world));
}
