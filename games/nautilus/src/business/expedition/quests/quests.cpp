#include "nautilus/business/expedition/quests.hpp"
#include "nautilus/ecs/components/character.hpp"
#include "gamekit/dialogue/dialogue.hpp"
#include "gamekit/loot/loot.hpp"
#include <bit>
#include <random>
#include <stdexcept>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::expedition::quests {
namespace {
constexpr uint32_t id(Choice choice){return static_cast<uint32_t>(choice);}
enum Condition : uint32_t { unavailable,offered,active,payable };
constexpr uint32_t desk=1,end=2;
const gamekit::dialogue::DialogueGraph dialogue({
    {desk,{{id(Choice::accept),end,offered},{id(Choice::progress),desk,active},
           {id(Choice::claim),end,payable},{id(Choice::leave),end}}},
    {end,{}}
});
}

QuestReward roll_reward(uint64_t character,const std::string& quest_id,
                        const gamekit::loot::Table& table,const std::vector<std::string>& items){
    // 角色和任务决定样本，不受场景顺序或其他角色抽取次数影响。
    std::vector<uint32_t> seed(quest_id.begin(),quest_id.end());
    seed.push_back(static_cast<uint32_t>(character));
    seed.push_back(static_cast<uint32_t>(character>>32));
    std::seed_seq sequence(seed.begin(),seed.end());
    std::mt19937_64 rng(sequence);
    const double sample[]={static_cast<double>(rng()>>11)*0x1.0p-53};
    const auto drops=gamekit::loot::roll(table,sample);
    if(!drops||drops->size()!=1)throw std::logic_error("任务掉落数量异常");
    const auto [item,quantity]=*drops->begin();
    return {items.at(item-1),quantity};
}

uint32_t Service::condition(uint64_t character,uint64_t round)const{
    if(!character||!round)return unavailable;
    const auto it=journals_.find(character);
    if(it==journals_.end())return offered;
    const auto& journal=it->second;
    const auto entry=journal.rounds.find(round);
    if(entry==journal.rounds.end())
        return round>journal.rounds.rbegin()->first&&journal.quest.available(round)?offered:unavailable;
    if(!entry->second.objective.complete())return active;
    return entry->second.reward.claimed?unavailable:payable;
}

std::vector<Choice> Service::options(uint64_t character,uint64_t round)const{
    const uint32_t conditions[]={condition(character,round)};
    std::vector<Choice> choices;
    for(auto choice:dialogue.options(desk,conditions).choices)choices.push_back(static_cast<Choice>(choice));
    return choices;
}

std::optional<QuestView> Service::view(uint64_t character,uint64_t round)const{
    const auto it=journals_.find(character);
    if(it==journals_.end())return {};
    const auto entry=it->second.rounds.find(round);
    if(entry==it->second.rounds.end())return {};
    const auto& state=entry->second;
    return QuestView{character,round,state.objective.current(),state.objective.target(),state.objective.complete(),
                     state.reward.claimed,state.reward.item_definition_id,state.reward.quantity};
}

bool Service::accept(uint64_t character,uint64_t round,uint64_t target,QuestReward reward){
    const uint32_t conditions[]={condition(character,round)};
    if(!target||!reward.quantity||reward.item_definition_id.empty()||reward.claimed||
       !dialogue.choose(desk,id(Choice::accept),conditions))return false;
    auto& journal=journals_[character];
    if(!journal.quest.accept(round))return false;
    journal.rounds.emplace(round,Round{gamekit::objective::Counter(target),std::move(reward),{}});
    return true;
}

bool Service::record(uint64_t character,uint64_t fact_id){
    auto it=journals_.find(character);
    if(it==journals_.end()||!fact_id)return false;
    auto& journal=it->second;
    auto& [round,state]=*journal.rounds.rbegin();
    if(state.objective.complete()||!counted_.insert(fact_id).second)return false;
    state.facts.push_back(fact_id);
    if(state.objective.add()==gamekit::objective::Update::completed&&
       !journal.quest.complete(journal.quest.capture().attempt,true,round))
        throw std::logic_error("勘探任务轮次与进度不一致");
    return true;
}

bool Service::apply_fact(const exploration::Fact& fact){
    return fact.planet&&std::has_single_bit(fact.discovery)&&(fact.discovery&collection_entries)&&
           record(fact.character,fact.fact_id);
}

bool Service::claim(uint64_t character,uint64_t round,const std::function<bool(const QuestReward&)>& deliver){
    const uint32_t conditions[]={condition(character,round)};
    if(!deliver||!dialogue.choose(desk,id(Choice::claim),conditions))return false;
    auto& reward=journals_.at(character).rounds.at(round).reward;
    if(!deliver(reward))return false;
    reward.claimed=true;
    return true;
}

bool Service::valid_for(const std::function<bool(uint64_t)>& valid_character,const exploration::Service& source,
                        const std::function<bool(const std::string&)>& valid_item)const{
    for(const auto& [character,journal]:journals_){
        if(!valid_character(character))return false;
        for(const auto& [round,state]:journal.rounds){
            if(!valid_item(state.reward.item_definition_id))return false;
            for(const auto id:state.facts){
                const auto fact=source.fact(id);
                if(!fact||fact->character!=character)return false;
            }
        }
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node rows(YAML::NodeType::Sequence);
    for(const auto& [character,journal]:journals_){
        for(const auto& [round,state]:journal.rounds){
            YAML::Node row;
            row["character"]=character;
            row["round"]=round;
            row["target"]=state.objective.target();
            row["facts"]=state.facts;
            row["item_definition_id"]=state.reward.item_definition_id;
            row["quantity"]=state.reward.quantity;
            row["claimed"]=state.reward.claimed;
            rows.push_back(row);
        }
    }
    return rows;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=7||!row["facts"].IsSequence()||!row["item_definition_id"].IsScalar())return false;
            const auto character=row["character"].as<uint64_t>(),round=row["round"].as<uint64_t>();
            QuestReward reward{row["item_definition_id"].as<std::string>(),row["quantity"].as<uint32_t>()};
            if(!candidate.accept(character,round,row["target"].as<uint64_t>(),std::move(reward)))return false;
            // 从事实重建进度、完成资格与去重索引。恢复时不调用交付端口。
            for(const auto& fact:row["facts"])if(!candidate.record(character,fact.as<uint64_t>()))return false;
            if(row["claimed"].as<bool>()){
                auto& state=candidate.journals_.at(character).rounds.at(round);
                if(!state.objective.complete())return false;
                state.reward.claimed=true;
            }
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::expedition::quests
