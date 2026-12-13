#include "nautilus/business/industry/production.hpp"
#include "nautilus/business/industry/supply_networks.hpp"
#include "nautilus/business/civilization/population.hpp"
#include "nautilus/business/civilization/research.hpp"
#include "../../building_ids.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business;
using namespace nautilus::business::industry;
using namespace test_buildings;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto config=load_industry_config(argv[1]);
    const auto& catalog=config.construction;
    terraforming::Service terrain;
    construction::Service buildings;
    CHECK(terrain.create(10,130,std::vector<int32_t>(terraforming::columns*terraforming::rows,200)));
    const auto build=[&](uint32_t kind,uint32_t cell){
        using namespace community::property;
        const AccessDecision permit{{1,10,Action::build},true,Reason::none};
        const auto site=*terrain.view(10,130);
        const auto plan=buildings.plan_build(catalog,site,kind,{cell},cell+1,1,permit);
        CHECK(plan&&buildings.commit(*plan,catalog,site,permit));
        return plan->building.id;
    };
    const auto home=build(cabin,9),store=build(warehouse,19),farm=build(farmland,21);
    civilization::population::Service city;
    supply_networks::Service grid;
    CHECK(city.move_in(1,home,buildings,catalog));
    CHECK(grid.configure(10,0,{{store,farm,true,false,1}},buildings));
    civilization::research::Service science;
    production::Service factory;
    CHECK(!factory.start(store,11,0,buildings,config,science));
    CHECK(science.start_project(1,12,{{1,1}}));
    CHECK(science.advance_research(1,12,1,1,{1,12,10,NAUTILUS_FOUND_WOOD},1));
    CHECK(!factory.start(farm,11,0,buildings,config,science,1,1));
    CHECK(science.grant(1,12,1,11,true));
    const auto first=factory.start(farm,11,0,buildings,config,science,1,1);
    const auto second=factory.start(farm,11,0,buildings,config,science);
    CHECK(first&&second&&second->started_at_ms==first->ready_at_ms());
    CHECK(first->plan.inputs.front().item=="nautilus_seed"&&factory.references(11));
    auto full=factory;
    const auto capacity=catalog.building(farmland)->production->capacity(1);
    for(uint32_t i=2;i<capacity;++i)CHECK(full.start(farm,11,0,buildings,config,science));
    CHECK(!full.start(farm,11,0,buildings,config,science)&&full.view(farm)->jobs.size()==capacity);
    CHECK(!factory.finish(farm,11,first->job_id,first->revision,false));
    CHECK(!factory.finish(farm,12,first->job_id,first->revision,true));
    CHECK(factory.finish(farm,11,first->job_id,first->revision,true)==first->plan.inputs);
    CHECK(!factory.finish(farm,11,second->job_id,second->revision,true));
    const auto job=factory.view(farm)->jobs.front();
    CHECK(job.started_at_ms==0&&job.revision>second->revision);
    const auto shift=[&](uint64_t period,uint64_t now,int64_t power,int64_t freight,production::Block expected){
        CHECK(city.advance_settlement(10,period,{{1,farm}},1,true,buildings,catalog));
        const auto plan=grid.plan_supply(10,1,period,{{store,power,0}},{{farm,{1,0,freight},0,store}},buildings,terrain);
        CHECK(plan&&grid.commit(*plan,buildings,terrain));
        CHECK(factory.advance(farm,period,now,buildings,city,grid));
        CHECK(factory.view(farm)->block==expected);
        if(expected==production::Block::none)CHECK(grid.consume(farm,period,{1,0,1}));
        CHECK(!factory.advance(farm,period,now+1,buildings,city,grid));
    };
    using production::Block;
    CHECK(!factory.advance(farm,UINT64_MAX,100,buildings,city,grid));
    CHECK(factory.advance(farm,1,100,buildings,city,grid));
    CHECK(factory.view(farm)->block==Block::workforce);
    shift(2,200,0,1,Block::power);
    shift(3,300,1,0,Block::freight);
    CHECK(factory.view(farm)->work_ms==0);
    shift(4,300+job.ready_at_ms()/2,1,1,Block::none);
    const auto snapshot=YAML::Dump(factory.save());
    production::Service loaded;
    CHECK(loaded.restore(YAML::Load(snapshot))&&loaded.view(farm)==factory.view(farm));
    CHECK(loaded.valid_for(buildings,config,[](uint64_t id){return id==11;}));
    CHECK(!loaded.valid_for(buildings,config,[](uint64_t){return false;}));
    auto invalid=YAML::Load(snapshot);
    invalid["lines"][0]["jobs"][0]["revision"]=0;
    CHECK(!loaded.restore(invalid)&&loaded.view(farm)==factory.view(farm));
    invalid=YAML::Load(snapshot);
    invalid["lines"][0]["jobs"][0]["output"]="nautilus_stone";
    production::Service forged;
    CHECK(forged.restore(invalid)&&!forged.valid_for(buildings,config,[](uint64_t){return true;}));
    auto revised=config;
    revised.construction.recipes.at(job.plan.recipe_id).outputs.front().quantity+=1;
    CHECK(loaded.valid_for(buildings,revised,[](uint64_t){return true;}));
    CHECK(loaded.view(farm)->jobs.front().plan.outputs==job.plan.outputs);
    auto pending=loaded;
    const auto newer=pending.start(farm,11,loaded.view(farm)->now_ms,buildings,revised,science);
    CHECK(newer&&newer->plan.outputs.front().quantity==job.plan.outputs.front().quantity+1);
    factory=loaded;
    shift(5,300+job.ready_at_ms(),1,1,Block::none);
    CHECK(!factory.finish(farm,11,job.job_id,job.revision,true));
    // 满仓时丢弃候选，重启后仍可领，成功交付后才能移出队列。
    auto candidate=factory;
    CHECK(candidate.finish(farm,11,job.job_id,job.revision,false)==job.plan.outputs);
    CHECK(!candidate.occupied(farm)&&factory.occupied(farm));
    CHECK(loaded.restore(factory.save()));
    CHECK(loaded.finish(farm,11,job.job_id,job.revision,false)==job.plan.outputs);
    CHECK(!loaded.finish(farm,11,job.job_id,job.revision,false)&&!loaded.references(11));
    loaded.forget_planet(10);
    CHECK(!loaded.view(farm));
}
