#include "nautilus/business/civilization/population.hpp"
#include "../../building_ids.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::community;
using namespace nautilus::business::industry;
using namespace nautilus::business::civilization;
using namespace test_buildings;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto catalog=load_industry_config(argv[1]).construction;
    terraforming::Service terrain;
    construction::Service buildings;
    const std::vector<int32_t> heights(terraforming::columns*terraforming::rows,200);
    CHECK(terrain.create(10,130,heights)&&terrain.create(20,130,heights));
    const auto build=[&](uint64_t planet,uint32_t kind,std::vector<uint32_t> cells,uint32_t entrance){
        const property::AccessDecision permit{{1,planet,property::Action::build},true,property::Reason::none};
        const auto site=*terrain.view(planet,130);
        const auto plan=buildings.plan_build(catalog,site,kind,cells,entrance,1,permit);
        CHECK(plan&&buildings.commit(*plan,catalog,site,permit));
        return plan->building.id;
    };
    const auto home=build(10,cabin,{9,10},1),factory=build(10,furnace,{19},18);
    const auto farm=build(10,farmland,{21},22);
    const auto remote=build(20,cabin,{9},1),work=build(20,furnace,{19},18);
    population::Service city;
    CHECK(!city.move_in(0,home,buildings,catalog)&&!city.move_in(1,factory,buildings,catalog));
    CHECK(city.move_in(1,home,buildings,catalog)&&city.move_in(2,home,buildings,catalog));
    CHECK(!city.move_in(1,remote,buildings,catalog)&&!city.move_in(3,home,buildings,catalog));
    CHECK(city.occupied(home)&&!city.occupied(factory)&&city.view(10)->stats.residents==2);
    const auto shift=[&](uint64_t period,const std::vector<population::Assignment>& jobs){
        return city.advance_settlement(10,period,jobs,2,true,buildings,catalog);
    };
    CHECK(!shift(0,{})&&!shift(1,{{1,home}})&&!shift(1,{{1,work}})&&!shift(1,{{3,factory}}));
    CHECK(!shift(1,{{1,factory},{1,farm}})&&!shift(1,{{1,factory},{2,factory}}));
    CHECK(!city.advance_settlement(10,1,{{1,factory}},2,false,buildings,catalog));
    CHECK(!city.advance_settlement(10,1,{{1,factory},{2,farm}},1,true,buildings,catalog));
    CHECK(city.view(10)->period==0&&shift(1,{{2,farm},{1,factory}}));
    CHECK(!shift(1,{})&&!shift(2,{{1,factory},{2,factory}})&&!city.move_out(1));
    CHECK(city.occupied(factory)&&city.workforce(factory,1)==1&&city.workforce(factory,2)==0);
    CHECK(city.assignment(1,1)->facility==factory&&!city.assignment(1,2));
    CHECK(city.view(10)->stats.employed==2&&city.view(10)->assignments.front().resident==1);

    const auto saved=YAML::Dump(city.save());
    population::Service loaded;
    CHECK(loaded.restore(YAML::Load(saved))&&loaded.valid_for(buildings,catalog));
    CHECK(loaded.view(10)==city.view(10)&&!loaded.valid_for(construction::Service{},catalog));
    CHECK(!loaded.advance_settlement(10,1,{},0,false,buildings,catalog));
    auto bad=YAML::Load(saved);
    bad["settlements"][0]["residents"][1]["facility"]=factory;
    CHECK(!loaded.restore(bad)&&YAML::Dump(loaded.save())==saved);
    bad=YAML::Load(saved);
    bad["settlements"][0]["residents"][1]["id"]=1;
    CHECK(!loaded.restore(bad)&&YAML::Dump(loaded.save())==saved);
    CHECK(loaded.advance_settlement(10,2,{},0,false,buildings,catalog));
    CHECK(!loaded.occupied(factory)&&!loaded.assignment(1,1)&&loaded.move_out(1));
    CHECK(loaded.view(10)->stats.departures==1&&loaded.move_in(1,remote,buildings,catalog));
    CHECK(!loaded.advance_settlement(20,1,{{1,work}},1,true,buildings,catalog));
    CHECK(loaded.advance_settlement(20,2,{{1,work}},1,true,buildings,catalog));
    loaded.forget_planet(10);
    CHECK(!loaded.view(10)&&!loaded.occupied(home)&&loaded.workforce(work,2)==1);
}
