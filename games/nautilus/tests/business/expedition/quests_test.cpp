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
    const auto journal=service.journal(11);
    CHECK(journal.latest==8&&journal.last_day==0&&journal.pending.size()==2&&journal.pending.front().round==7);
    CHECK(service.journal(12).pending.empty());
    CHECK(service.restore(YAML::Load(YAML::Dump(service.save()))));
    CHECK(!service.claim(12,7,give)&&service.claim(11,7,give)&&!service.claim(11,7,give));
    CHECK(service.options(11,7).front()==Choice::leave&&deliveries==1);
    const auto saved=YAML::Dump(service.save());
    quests::Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&!restored.claim(11,7,give)&&!restored.apply_fact(remote));
    const auto character=[](auto id){return id==11;};
    const auto valid_item=[&](const auto& id){return id==item;};
    const auto invalid=[](const auto&){return false;};
    CHECK(restored.valid_for(character,discoveries,valid_item,valid_item));
    CHECK(!restored.valid_for(character,{},valid_item,valid_item));
    CHECK(!restored.valid_for(character,discoveries,invalid,valid_item));
    auto bad=YAML::Load(saved);
    bad[1]["claimed"]=true;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[1]["facts"].push_back(wood.fact_id);
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);
    bad=YAML::Load(saved);
    bad[0]["facts"][0]=other.fact_id;
    CHECK(restored.restore(bad)&&!restored.valid_for(character,discoveries,valid_item,valid_item));

    quests::Service daily;
    CHECK(daily.accept(11,7,1,reward)&&daily.apply_fact(wood));
    const auto today=daily.accept_daily(11,1,reward);
    CHECK(today&&today->round==8&&!daily.apply_fact(wood)&&daily.apply_fact(remote));
    CHECK(daily.restore(YAML::Load(YAML::Dump(daily.save()))));
    CHECK(!daily.accept_daily(11,1,reward)&&daily.accept_daily(11,2,reward));
    CHECK(daily.journal(11).last_day==2);
    bad=daily.save();
    bad[2]["day"]=1;
    CHECK(!daily.restore(bad));

    quests::Service samples;
    CHECK(!samples.accept(11,1,1,reward,quests::Sample{item,0}));
    CHECK(samples.accept(11,1,1,reward,quests::Sample{item,1}));
    unsigned consumed=0;
    auto consume=[&](const quests::Sample& sample){
        CHECK(sample.item_definition_id==item&&sample.quantity==1);
        ++consumed;
        return true;
    };
    CHECK(!samples.deliver_sample(11,1,consume)&&samples.apply_fact(wood));
    CHECK(samples.options(11,1).front()==Choice::deliver&&!samples.view(11,1)->completed);
    CHECK(!samples.accept(11,2,1,reward)&&!samples.claim(11,1,give));
    CHECK(!samples.deliver_sample(11,1,invalid)&&!samples.view(11,1)->delivered);
    CHECK(samples.restore(YAML::Load(YAML::Dump(samples.save()))));
    CHECK(!samples.valid_for(character,discoveries,valid_item,invalid));
    CHECK(!samples.deliver_sample(12,1,consume)&&samples.deliver_sample(11,1,consume));
    CHECK(samples.view(11,1)->completed&&samples.claim(11,1,give)&&samples.accept(11,2,1,reward));
    CHECK(samples.restore(YAML::Load(YAML::Dump(samples.save()))));
    CHECK(!samples.deliver_sample(11,1,consume)&&consumed==1);
    bad=samples.save();
    bad[0]["delivered"]=false;
    CHECK(!samples.restore(bad));
    bad=samples.save();
    bad[1]["delivered"]=true;
    CHECK(!samples.restore(bad));
}
