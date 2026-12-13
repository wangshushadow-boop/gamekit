#include "nautilus/business/industry/planetary_engineering.hpp"
#include "nautilus/business/industry/supply_networks.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::industry;
using namespace nautilus::business::community;
using namespace planetary_engineering;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    WorldDirectory world;
    CHECK(world.add(UniverseRecord{1,42})&&world.add(PlayerRecord{1,{}})&&world.add(PlayerRecord{2,{}}));
    for(auto planet:{10u,11u,12u}){
        CHECK(world.add(PlanetRecord{planet,1,1})&&world.place_planet(planet,{1,2000*(planet-9)}));
        CHECK(world.own_planet(planet,planet==12?2:1));
    }
    CHECK(world.set_home(1,11));
    const auto catalog=load_industry_config(argv[1]).construction;
    const property::AccessDecision permit{{1,10,property::Action::build},true,property::Reason::none};
    terraforming::Service terrain;
    construction::Service buildings;
    CHECK(terrain.create(10,130,std::vector<int32_t>(terraforming::columns*terraforming::rows,200)));
    const auto site=*terrain.view(10,130);
    const auto kind=std::ranges::find(catalog.buildings,true,&BuildingDefinition::planetary_engine);
    CHECK(kind!=catalog.buildings.end());
    const auto plan=buildings.plan_build(catalog,site,kind->id,{9},1,1,permit);
    CHECK(plan&&buildings.commit(*plan,catalog,site,permit));
    const auto engine=plan->building.id;
    supply_networks::Service grid;
    CHECK(grid.configure(10,0,{},buildings));
    auto supply=[&](uint64_t period,int64_t power){
        const auto delivery=grid.plan_supply(10,1,period,{{engine,power,0}},{{engine,{power}}},buildings,terrain);
        CHECK(delivery&&grid.commit(*delivery,buildings,terrain));
    };

    property::Service rights;
    Service projects;
    const Request blocked{1,10,engine,0,{1,6000}};
    const auto hits=projects.encounters(world,blocked);
    CHECK(hits.size()==2&&hits[0].planet==11&&hits[0].progress==.5&&hits[1].planet==12);
    CHECK(!projects.start(world,rights,blocked,0));
    CHECK(!projects.start(world,rights,{1,10,engine,0,{1,-1000}},0));
    CHECK(!projects.start(world,rights,{2,10,engine,0,{1,1000}},0));
    CHECK(!projects.start(world,rights,{1,10,engine,0,{2,1000}},0));
    const Request move{1,10,engine,0,{1,2000,2000}};
    const auto first=projects.start(world,rights,move,0);
    CHECK(first&&first->energy==2&&!projects.start(world,rights,move,0));
    const auto id=first->id;
    CHECK(!projects.advance(id,world,rights,grid,0)&&!projects.pause(id,2,true));
    CHECK(projects.pause(id,1,true));
    supply(1,1);
    CHECK(!projects.advance(id,world,rights,grid,0)&&projects.pause(id,1,false));
    const auto partial=projects.advance(id,world,rights,grid,0);
    CHECK(partial&&partial->spent==1&&!partial->complete&&partial->period==1);
    CHECK(!projects.advance(id,world,rights,grid,0)&&grid.consume(engine,1,{1}));
    Service loaded;
    const auto state=YAML::Dump(projects.save());
    CHECK(loaded.restore(YAML::Load(state))&&loaded.view(id)==partial);
    CHECK(loaded.valid_for(world)&&!loaded.valid_for(world,[](const Request&){return false;}));
    auto corrupt=YAML::Load(state);
    corrupt["projects"][0]["spent"]=3;
    CHECK(!loaded.restore(corrupt)&&loaded.view(id)==partial);
    auto diverted=YAML::Load(state);
    diverted["projects"][0]["destination"]=std::vector<int64_t>{6000,0,0};
    Service forged;
    CHECK(forged.restore(diverted)&&!forged.valid_for(world));
    CHECK(!projects.cancel(id,2)&&projects.cancel(id,1)&&!projects.cancel(id,1));
    CHECK(!projects.references_engine(engine)&&!projects.references_planet(10));
    supply(2,3);
    const auto done=loaded.advance(id,world,rights,grid,1);
    CHECK(done&&done->complete&&done->spent==2&&!loaded.advance(id,world,rights,grid,1));
    CHECK(grid.consume(engine,2,{1})&&world.placements().at(10)==done->origin);

    const Request merge{1,10,engine,11,{1,4000}};
    const Relocation home{Relocation::Kind::home,1,11,10,0};
    const Relocation inventory{Relocation::Kind::inventory,8,11,10,7};
    CHECK(!projects.start(world,rights,merge,1));
    CHECK(!projects.start(world,rights,merge,1,{home,home}));
    auto foreign=world;
    CHECK(foreign.transfer_planet(11,1,2)&&!projects.start(foreign,rights,merge,1));
    const auto combine=projects.start(world,rights,merge,1,{home,inventory});
    CHECK(combine&&projects.references_planet(11));
    const auto job=combine->id;
    CHECK(loaded.restore(projects.save())&&loaded.view(job)==combine);
    supply(3,2);
    CHECK(!projects.advance(job,world,rights,grid,2,{home}));
    auto changed=inventory;
    ++changed.revision;
    CHECK(!projects.advance(job,world,rights,grid,2,{home,changed}));
    CHECK(!projects.advance(job,foreign,rights,grid,2,{home,inventory}));
    auto stale=world;
    CHECK(stale.place_planet(12,{1,7000})&&!projects.advance(job,stale,rights,grid,2,{home,inventory}));
    CHECK(rights.declare_safety(world,1,11,true,1,1,false));
    CHECK(!projects.advance(job,world,rights,grid,2,{home,inventory}));
    CHECK(projects.view(job)==combine&&world.home(1)==11&&grid.view(engine)->available.energy==2);
    CHECK(rights.declare_safety(world,1,11,false,2,1,false));
    CHECK(!projects.start(world,rights,merge,2,{home,inventory}));
    const auto result=projects.advance(job,world,rights,grid,3,{home,inventory});
    CHECK(result&&result->complete&&result->relocations==combine->relocations);
    CHECK(!projects.references_planet(11)&&!projects.cancel(job,1));
    CHECK(loaded.restore(projects.save())&&loaded.view(job)==result);
    auto invalid=projects.save();
    invalid["projects"][0]["relocations"][1]["to"]=11;
    CHECK(!loaded.restore(invalid)&&loaded.view(job)==result);
}
