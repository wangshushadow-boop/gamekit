#include "nautilus/business/expedition/quests.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::expedition;
using quests::Choice;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto item=load_game_config(argv[1]).items.inventory.roles.stone;
    const QuestReward reward{item,2};
    exploration::Service discoveries;
    const auto wood=*discoveries.survey(11,22,NAUTILUS_FOUND_WOOD);
    const auto other=*discoveries.survey(12,22,NAUTILUS_FOUND_WOOD);
    const auto remote=*discoveries.survey(11,23,NAUTILUS_FOUND_WOOD);
    quests::Service service;
    CHECK(!service.accept(0,1,1,reward)&&!service.accept(11,0,1,reward)&&!service.accept(11,1,0,reward));
    CHECK(!service.accept(11,1,1,{item,0})&&!service.accept(11,1,1,{item,1,true}));
    CHECK(!service.references_character(11)&&!service.apply_fact(other));
    CHECK(service.options(11,7).front()==Choice::accept&&service.accept(11,7,2,reward));
    CHECK(service.options(11,7).front()==Choice::progress&&!service.accept(11,8,1,reward));
    CHECK(service.apply_fact(wood)&&!service.apply_fact(wood)&&!service.apply_fact(other));
    CHECK(service.view(11,7)->progress==1&&!service.view(11,7)->completed);
    CHECK(service.restore(YAML::Load(YAML::Dump(service.save())))&&!service.apply_fact(wood));
    unsigned deliveries=0;
    const auto give=[&](const QuestReward& prize){CHECK(prize==reward);++deliveries;return true;};
    CHECK(!service.claim(11,7,give)&&service.apply_fact(remote));
    CHECK(service.view(11,7)->completed&&service.options(11,7).front()==Choice::claim);
    CHECK(!service.claim(11,7,[](const auto&){return false;})&&!service.view(11,7)->claimed);
    // 上一轮待领取时可以开始新轮，但旧发现和旧轮次不能再用。
    CHECK(!service.accept(11,7,1,reward)&&!service.accept(11,6,1,reward));
    CHECK(service.accept(11,8,1,{item,3})&&!service.apply_fact(wood)&&service.view(11,8)->progress==0);
    CHECK(service.restore(YAML::Load(YAML::Dump(service.save()))));
    CHECK(!service.claim(12,7,give)&&service.claim(11,7,give)&&!service.claim(11,7,give));
    CHECK(service.options(11,7).front()==Choice::leave&&deliveries==1);
    const auto saved=YAML::Dump(service.save());
    quests::Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&!restored.claim(11,7,give)&&!restored.apply_fact(remote));
    const auto character=[](auto id){return id==11;};
    const auto valid_item=[&](const auto& id){return id==item;};
    CHECK(restored.valid_for(character,discoveries,valid_item));
    CHECK(!restored.valid_for(character,{},valid_item));
    CHECK(!restored.valid_for(character,discoveries,[](const auto&){return false;}));
    auto bad=YAML::Load(saved);
    bad[1]["claimed"]=true;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[1]["facts"].push_back(wood.fact_id);
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);
    bad=YAML::Load(saved);
    bad[0]["facts"][0]=other.fact_id;
    CHECK(restored.restore(bad)&&!restored.valid_for(character,discoveries,valid_item));
}
