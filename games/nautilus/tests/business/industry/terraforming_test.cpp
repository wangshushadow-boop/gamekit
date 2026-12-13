#include "nautilus/business/industry/terraforming.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/rules/organizations.hpp"
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::community;
using namespace nautilus::business::industry::terraforming;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    WorldDirectory world;
    CHECK(world.add(UniverseRecord{1,1})&&world.add(PlayerRecord{1,"owner"}));
    CHECK(world.add(PlanetRecord{10,1,1})&&world.place_planet(10,{1})&&world.own_planet(10,1));
    gamekit::organization::OrganizationManager guilds(organization_rules(argv[1]));
    social::Service social;
    diplomacy::Service diplomacy;
    property::Service access;
    const property::Context context{world,social,guilds,diplomacy};
    const auto permit=access.evaluate_access(context,{1,10,property::Action::terraform});
    const auto visit=access.evaluate_access(context,{1,10,property::Action::land});

    Service service;
    constexpr uint32_t block=130;
    const std::vector<int32_t> flat(columns*rows,200);
    CHECK(!service.create(10,1,flat)&&!service.create(10,block+1,flat));
    CHECK(!service.create(10,block+128,flat)&&!service.create(10,block,{0}));
    CHECK(service.create(10,block,flat)&&!service.create(10,block,flat));
    CHECK(service.create(10,block+columns,flat)&&service.regions(10).size()==2);
    Edits dig;
    dig.terrain={{{0,0,2,1},100},{{2,0,1,1},-50},{{3,0,1,1},gamekit::terrain::Cavity{25,85}}};
    CHECK(!service.plan_terraform(10,block,dig,1,visit));
    CHECK(!service.plan_terraform(10,block,{},1,permit));
    const auto plan=service.plan_terraform(10,block,dig,1,permit);
    CHECK(plan&&plan->materials==1&&plan->impacts.size()==4&&plan->after.revision==2);
    CHECK(plan->before.supports(0,200)&&!plan->after.supports(0,200)&&plan->after.supports(0,300));
    CHECK(service.view(10,block)==plan->before&&!service.commit(*plan,visit));
    auto changed=*plan;
    changed.materials=0;
    CHECK(!service.commit(changed,permit));
    CHECK(service.commit(*plan,permit)&&!service.commit(*plan,permit));
    CHECK(!service.plan_terraform(10,block,dig,1,permit)&&service.view(10,block+columns)->revision==1);
    dig.terrain={{{3,0,1,1},-115}};
    CHECK(!service.plan_terraform(10,block,dig,2,permit));
    dig.terrain={{{columns-1,0,2,1},1}};
    CHECK(!service.plan_terraform(10,block,dig,2,permit));

    Edits fill;
    fill.water.resize(columns*rows);
    fill.water[0].inflow_m3_s=3;
    const auto risk=service.plan_terraform(10,block,fill,2,permit);
    CHECK(risk&&risk->downstream_risk&&!service.commit(*risk,permit));
    CHECK(service.view(10,block)==plan->after);
    fill.accept_downstream=true;
    const auto lake=service.plan_terraform(10,block,fill,2,permit);
    CHECK(lake&&service.commit(*lake,permit)&&lake->impacts.size()==3);
    const auto& water=lake->after.volumes_m3;
    CHECK(std::accumulate(water.begin(),water.end(),0.)==3);
    CHECK(!lake->after.passable(1)&&!lake->after.supports(1,300)&&lake->after.level_m(1)>3);
    CHECK(!lake->after.passable(columns*rows)&&!lake->after.level_m(columns*rows));
    const auto saved=YAML::Dump(service.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.valid_for(world));
    CHECK(restored.regions(10)==service.regions(10)&&!restored.valid_for(WorldDirectory{}));
    auto bad=YAML::Load(saved);
    bad[0]["volumes_m3"][0]=-1;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[0]["heights_cm"][3]=85;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad.push_back(bad[0]);
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);
    restored.forget_planet(10);
    CHECK(restored.regions(10).empty()&&restored.valid_for(WorldDirectory{}));
}
