#include "nautilus/game_host.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>

using namespace nautilus;
namespace fs=std::filesystem;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

template<class F> void rejects(F operation){
    try{operation();}catch(const std::exception&){return;}
    CHECK(false);
}
uint32_t count(const CharacterData& character,std::string_view item){
    uint32_t total=0;
    for(const auto& row:character.stacks)if(row.definition_id==item)total+=row.quantity;
    return total;
}
int main(int argc,char** argv){
    CHECK(argc==2);
    const fs::path root=argv[1],fixture=root/"quest_fixture";
    fs::create_directories(fixture);
    fs::copy(root/"config",fixture/"config",fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    const auto definitions=fixture/"config/definitions";
    // 只追加定义，让新任务通过继承复用图鉴规则和掉落表。
    {
        std::ofstream quests(definitions/"quests/quests.yaml",std::ios::app);
        quests<<"\n  - {id: lumberjack, extends: explorer, discoveries: [wood], loot_id: supplies}\n";
        std::ofstream loot(definitions/"loot/loot.yaml",std::ios::app);
        loot<<"\n  - {id: supplies, extends: explorer_supply, entries: [{item_definition_id: nautilus_stone, quantity: 1, weight: 1}]}\n";
        CHECK(quests&&loot);
    }
    auto host=GameHost::create_local(fixture,42,1,1,1);
    auto tune=[&](std::string_view key,std::string_view yaml){host->apply_section(key,yaml,false);};
    rejects([&]{tune("definitions.quests[explorer].discoveries","[wood, wood]");});
    rejects([&]{tune("definitions.quests[explorer].discoveries","[missing]");});
    rejects([&]{tune("definitions.quests[explorer].loot_id","missing");});
    rejects([&]{tune("definitions.loot[supplies].entries[0].item_definition_id","missing");});
    rejects([&]{tune("definitions.loot[supplies].entries[0].weight","0");});
    rejects([&]{tune("definitions.loot[supplies].entries[0].quantity","0");});
    tune("definitions.loot[supplies].entries[0].quantity","2");
    tune("items.inventory.defaults.bag_weight_g","500");
    CHECK(host->submit_input(0,0,0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    host->update(40);
    auto player=host->capture_character(1);
    CHECK(count(player,"nautilus_wood")==1&&count(player,"nautilus_stone")==0);
    CHECK(player.quest_rewards.size()==1&&!player.quest_rewards.at("lumberjack").claimed);
    CHECK(player.quest_rewards.at("lumberjack").quantity==2);
    // 满包时冻结首次抽取的结果，后续改表、重启和补发都不会改变这笔奖励。
    tune("definitions.loot[supplies].entries[0].quantity","3");
    host->update(100);
    CHECK(host->capture_character(1).quest_rewards==player.quest_rewards);
    const auto saved=host->save();
    host=GameHost::restore(fixture,saved);
    CHECK(host->capture_character(1).bag_weight_g==500);
    host->update(40);
    CHECK(host->capture_character(1).quest_rewards==player.quest_rewards);
    tune("items.inventory.defaults.bag_weight_g","2000");
    host->update(40);
    player=host->capture_character(1);
    CHECK(player.quest_rewards.at("lumberjack").claimed&&count(player,"nautilus_stone")==2);
    host=GameHost::restore(fixture,host->save());
    host->update(100);
    CHECK(count(host->capture_character(1),"nautilus_stone")==2);
    // 已有图鉴事实也能满足新条件，校验模式不能产生奖励。
    host->apply_section("definitions.quests[explorer].discoveries","[wood]",true);
    host->update(40);
    CHECK(host->capture_character(1).quest_rewards.size()==1);
    tune("definitions.quests[explorer].discoveries","[wood]");
    host->update(40);
    player=host->capture_character(1);
    const auto& reward=player.quest_rewards.at("explorer");
    CHECK(reward.claimed&&count(player,reward.item_definition_id)==reward.quantity);
    auto bad=YAML::Load(saved);
    auto rewards=bad["characters"][0]["quest_rewards"];
    rewards[0]["quest_id"]="unknown";
    rejects([&]{GameHost::restore(fixture,YAML::Dump(bad));});
    rewards[0]["quest_id"]="lumberjack";
    rewards.push_back(YAML::Clone(rewards[0]));
    rejects([&]{GameHost::restore(fixture,YAML::Dump(bad));});
}
