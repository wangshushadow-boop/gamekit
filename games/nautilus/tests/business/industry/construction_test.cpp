#include "nautilus/business/industry/construction.hpp"
#include "../../building_ids.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::community;
using namespace nautilus::business::industry;
using namespace test_buildings;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto catalog=load_industry_config(argv[1]).construction;
    const property::AccessDecision build{{1,10,property::Action::build},true,property::Reason::none};
    const property::AccessDecision other{{2,10,property::Action::build},true,property::Reason::none};
    const property::AccessDecision edit{{1,10,property::Action::terraform},true,property::Reason::none};
    const auto player=[](uint64_t id){return id==1||id==2;};

    terraforming::Service land;
    constexpr uint32_t count=terraforming::columns*terraforming::rows;
    CHECK(land.create(10,130,std::vector<int32_t>(count,200)));
    const auto site=*land.view(10,130);
    construction::Service service;
    CHECK(!service.plan_build(catalog,site,cabin,{9},1,1,edit));
    CHECK(!service.plan_build(catalog,site,cabin,{9},1,2,build));
    CHECK(!service.plan_build(catalog,site,cabin,{},1,1,build));
    CHECK(!service.plan_build(catalog,site,cabin,{count},1,1,build));
    CHECK(!service.plan_build(catalog,site,cabin,{9,9},1,1,build));
    CHECK(!service.plan_build(catalog,site,cabin,{7,8},6,1,build));
    CHECK(!service.plan_build(catalog,site,cabin,{9,10},12,1,build));
    const auto plan=service.plan_build(catalog,site,cabin,{9,10},1,1,build);
    CHECK(plan&&plan->cost.size()==2&&plan->cost[0].quantity==4&&plan->cost[1].quantity==2);
    auto changed=*plan;
    changed.cost.clear();
    CHECK(!service.commit(changed,catalog,site,build)&&!service.commit(*plan,catalog,site,other));
    CHECK(service.commit(*plan,catalog,site,build)&&!service.commit(*plan,catalog,site,build));
    CHECK(!service.passable(site,9)&&service.passable(site,1)&&service.valid_for(site));
    CHECK(!service.plan_build(catalog,site,bench,{10},11,1,build));
    CHECK(!service.plan_build(catalog,site,bench,{1},2,1,build));

    terraforming::Edits dig;
    dig.terrain={{{2,1,1,1},-1}};
    const auto cut=land.plan_terraform(10,130,dig,1,edit);
    CHECK(cut&&!service.valid_for(cut->after));
    terraforming::Edits water;
    water.water.resize(count);
    water.water[0].inflow_m3_s=3;
    const auto lake=land.plan_terraform(10,130,water,1,edit);
    CHECK(lake&&lake->after.supports(9,200)&&!lake->after.passable(1)&&!service.valid_for(lake->after));
    const auto factory=service.plan_build(catalog,site,furnace,{19},18,1,other);
    dig.terrain={{{7,6,1,1},1}};
    const auto hill=land.plan_terraform(10,130,dig,1,edit);
    CHECK(factory&&hill&&service.valid_for(hill->after)&&land.commit(*hill,edit));
    CHECK(!service.commit(*factory,catalog,hill->after,other));
    const auto next=service.plan_build(catalog,hill->after,furnace,{19},18,2,other);
    CHECK(next&&service.commit(*next,catalog,hill->after,other));
    // 入口仍干燥，但两侧积水，另两侧被小屋与厂房占据。
    auto island=hill->after;
    island.volumes_m3[17]=island.volumes_m3[26]=1;
    CHECK(service.passable(island,18)&&!service.valid_for(island));

    const auto saved=YAML::Dump(service.save());
    construction::Service loaded;
    CHECK(loaded.restore(YAML::Load(saved))&&loaded.valid_for(player,land,catalog));
    CHECK(loaded.buildings(10)==service.buildings(10)&&loaded.references(2));
    CHECK(!loaded.valid_for(player,terraforming::Service{},catalog));
    auto bad=YAML::Load(saved);
    bad["buildings"][0]["cells"][1]=9;
    CHECK(!loaded.restore(bad)&&YAML::Dump(loaded.save())==saved);
    const auto id=next->building.id;
    CHECK(!loaded.remove(id,1,build,false)&&!loaded.remove(id,2,other,false));
    CHECK(!loaded.remove(id,1,other,true)&&loaded.view(id)==next->building);
    CHECK(loaded.remove(id,1,other,false)&&!loaded.view(id)&&loaded.passable(hill->after,19));
    CHECK(!loaded.references(2)&&loaded.valid_for(island));
    loaded.forget_planet(10);
    CHECK(loaded.buildings(10).empty()&&!loaded.references(1));
}
