#include "nautilus/business/civilization/research.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus::business;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto config=nautilus::load_game_config(argv[1]);
    expedition::exploration::Service exploration;
    const auto wood=*exploration.survey(11,1,NAUTILUS_FOUND_WOOD);
    const auto stone=*exploration.survey(12,2,NAUTILUS_FOUND_STONE);
    const auto water=*exploration.survey(11,1,NAUTILUS_FOUND_WATER);
    const auto sample=expedition::exploration::plan_gather({11,wood.discovery},0,config);
    CHECK(sample&&sample->item==config.items.inventory.roles.wood);
    civilization::research::Service service;
    CHECK(!service.start_project(1,11,{{1,2,{2}},{2,1,{1}}}));
    CHECK(service.start_project(1,11,{{2,2,{1}},{1,3}}));
    CHECK(service.projects(11,1).contains(1)&&service.projects(12,1).empty());
    CHECK(!service.start_project(1,12,{{1,1}}));
    CHECK(!service.advance_research(1,11,3,2,wood,1));
    CHECK(!service.advance_research(1,11,3,1,stone,1));
    CHECK(!service.advance_research(1,11,3,1,water,1));
    CHECK(!service.advance_research(1,11,3,1,wood,0));
    CHECK(service.advance_research(1,11,3,1,wood,1));
    CHECK(!service.advance_research(1,11,3,1,wood,1));
    CHECK(!service.advance_research(1,11,3,1,wood,2));
    CHECK(!service.advance_research(1,12,4,1,stone,2));
    CHECK(!service.authorize(1,12,13,true));
    CHECK(service.authorize(1,11,12,true));
    CHECK(service.projects(12,1).at(1).collaborators.contains(12));
    CHECK(!service.grant(1,11,1,13,true));
    CHECK(!service.advance_research(1,12,4,1,stone,3));
    CHECK(service.advance_research(1,12,4,1,stone,2));
    CHECK(service.authorize(1,11,12,false));
    CHECK(service.projects(12,1).empty());
    CHECK(!service.advance_research(1,12,5,2,stone,1));
    const auto result=service.view(1,1);
    CHECK(result&&result->progress.unlocked()&&result->samples==(wood.discovery|stone.discovery));
    CHECK(result->contributions.at(11)==1&&result->contributions.at(12)==2);
    CHECK(service.allows(1,1,11)&&!service.allows(1,1,12));
    CHECK(service.grant(1,11,1,13,true)&&!service.grant(1,13,1,12,true));
    CHECK(!service.allows(1,2,11)&&service.advance_research(1,11,5,2,wood,1));
    CHECK(service.start_project(2,11,{{1,1}})&&!service.advance_research(2,11,5,1,wood,1));

    civilization::research::Service restored;
    CHECK(restored.restore(YAML::Load(YAML::Dump(service.save()))));
    CHECK(restored.references(11)&&restored.references(12)&&restored.references(13)&&!restored.references(14));
    CHECK(restored.valid_for(exploration,[](uint64_t id){return id>=11&&id<=13;}));
    CHECK(!restored.valid_for(exploration,[](uint64_t id){return id!=12;}));
    CHECK(!restored.valid_for({},[](uint64_t){return true;}));
    CHECK(!restored.advance_research(1,11,5,2,wood,1));
    CHECK(!restored.advance_research(1,12,6,2,stone,1));
    CHECK(restored.view(1,2)->progress.points==1&&restored.advance_research(1,11,6,2,wood,1));
    CHECK(restored.view(1,1)->licenses.contains(13)&&restored.allows(1,1,13));
    CHECK(restored.projects(13,1).size()==1&&restored.projects(13,2).empty());
    CHECK(restored.grant(1,11,1,13,false)&&!restored.allows(1,1,13)&&!restored.references(13));
    CHECK(restored.projects(13,1).empty());
    auto corrupt=service.save();
    corrupt[0]["inputs"][1]["fact_id"]=3;
    CHECK(!restored.restore(corrupt)&&restored.allows(1,2,11));
    corrupt=service.save();
    corrupt[0]["technologies"][0]["licenses"].push_back(13);
    CHECK(!restored.restore(corrupt)&&!restored.allows(1,1,13));
}
