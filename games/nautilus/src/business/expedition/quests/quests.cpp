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
enum Condition : uint32_t { unavailable,offered,active,awaiting_sample,payable };
constexpr uint32_t desk=1,end=2;
const gamekit::dialogue::DialogueGraph dialogue({
    {desk,{{id(Choice::accept),end,offered},{id(Choice::progress),desk,active},
           {id(Choice::deliver),end,awaiting_sample},{id(Choice::claim),end,payable},{id(Choice::leave),end}}},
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
    if(!entry->second.completed())return awaiting_sample;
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
    return QuestView{character,round,state.objective.current(),state.objective.target(),state.completed(),
                     state.reward.claimed,state.reward.item_definition_id,state.reward.quantity,state.sample,state.delivered};
}

JournalView Service::journal(uint64_t character)const{
    JournalView out;
    const auto it=journals_.find(character);
    if(it==journals_.end())return out;
    for(const auto& [round,state]:it->second.rounds){
        out.latest=round;
        if(state.day)out.last_day=state.day;
        // 按轮次先领旧奖，保留当前在途任务，避免未领奖历史撑大联机菜单。
        if(!state.reward.claimed&&(out.pending.size()<8||!state.completed()))out.pending.push_back(*view(character,round));
    }
    return out;
}

std::optional<QuestView> Service::accept_daily(uint64_t character,uint64_t day,QuestReward reward){
    if(!day)return {};
    uint64_t round=1;
    const auto it=journals_.find(character);
    if(it!=journals_.end()){
        const auto& rounds=it->second.rounds;
        for(const auto& [id,entry]:rounds)if(entry.day>=day)return {};
        if(!rounds.empty())round=rounds.rbegin()->first+1;
    }
    if(!round||!accept(character,round,1,std::move(reward)))return {};
    journals_.at(character).rounds.at(round).day=day;
    return view(character,round);
}

bool Service::accept(uint64_t character,uint64_t round,uint64_t target,QuestReward reward,std::optional<Sample> sample){
    const uint32_t conditions[]={condition(character,round)};
    if(!target||!reward.quantity||reward.item_definition_id.empty()||reward.claimed||
       (sample&&(!sample->quantity||sample->item_definition_id.empty()))||
       !dialogue.choose(desk,id(Choice::accept),conditions))return false;
    auto& journal=journals_[character];
    if(!journal.quest.accept(round))return false;
    journal.rounds.emplace(round,Round{gamekit::objective::Counter(target),std::move(reward),{},std::move(sample)});
    return true;
}

void Service::complete(Journal& journal,uint64_t round){
    if(!journal.quest.complete(journal.quest.capture().attempt,true,round))
        throw std::logic_error("勘探任务轮次与进度不一致");
}

bool Service::record(uint64_t character,uint64_t fact_id){
    auto it=journals_.find(character);
    if(it==journals_.end()||!fact_id)return false;
    auto& journal=it->second;
    auto& [round,state]=*journal.rounds.rbegin();
    if(state.objective.complete()||!counted_.insert(fact_id).second)return false;
    state.facts.push_back(fact_id);
    if(state.objective.add()==gamekit::objective::Update::completed&&!state.sample)complete(journal,round);
    return true;
}

bool Service::apply_fact(const exploration::Fact& fact){
    return fact.planet&&std::has_single_bit(fact.discovery)&&(fact.discovery&collection_entries)&&
           record(fact.character,fact.fact_id);
}

bool Service::deliver_sample(uint64_t character,uint64_t round,const std::function<bool(const Sample&)>& consume){
    const uint32_t conditions[]={condition(character,round)};
    if(!consume||!dialogue.choose(desk,id(Choice::deliver),conditions))return false;
    auto& journal=journals_.at(character);
    auto& state=journal.rounds.at(round);
    // 首次发现只作证明，实物按委托另扣。背包不足时仍停留在待交付阶段。
    if(!consume(*state.sample))return false;
    state.delivered=true;
    complete(journal,round);
    return true;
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
                        const std::function<bool(const std::string&)>& valid_item,
                        const std::function<bool(const std::string&)>& valid_sample)const{
    for(const auto& [character,journal]:journals_){
        if(!valid_character(character))return false;
        for(const auto& [round,state]:journal.rounds){
            if(!valid_item(state.reward.item_definition_id)||(state.sample&&!valid_sample(state.sample->item_definition_id)))return false;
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
            row["sample"]=YAML::Node(YAML::NodeType::Null);
            if(state.sample){
                row["sample"]["item_definition_id"]=state.sample->item_definition_id;
                row["sample"]["quantity"]=state.sample->quantity;
            }
            row["day"]=state.day;
            row["delivered"]=state.delivered;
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
            if(!row.IsMap()||row.size()!=10||!row["facts"].IsSequence()||!row["item_definition_id"].IsScalar())return false;
            const auto character=row["character"].as<uint64_t>(),round=row["round"].as<uint64_t>();
            QuestReward reward{row["item_definition_id"].as<std::string>(),row["quantity"].as<uint32_t>()};
            std::optional<Sample> sample;
            const auto input=row["sample"];
            if(!input.IsNull()){
                if(!input.IsMap()||input.size()!=2||!input["item_definition_id"].IsScalar())return false;
                sample=Sample{input["item_definition_id"].as<std::string>(),input["quantity"].as<uint32_t>()};
            }
            const auto day=row["day"].as<uint64_t>();
            if(day){
                const auto daily=candidate.accept_daily(character,day,std::move(reward));
                if(!daily||sample||daily->round!=round||row["target"].as<uint64_t>()!=1)return false;
            }else if(!candidate.accept(character,round,row["target"].as<uint64_t>(),std::move(reward),std::move(sample)))return false;
            // 从事实重建进度、完成资格与去重索引。恢复时不调用交付端口。
            for(const auto& fact:row["facts"])if(!candidate.record(character,fact.as<uint64_t>()))return false;
            auto& journal=candidate.journals_.at(character);
            auto& state=journal.rounds.at(round);
            if(row["delivered"].as<bool>()){
                if(!state.sample||!state.objective.complete())return false;
                state.delivered=true;
                complete(journal,round);
            }
            if(row["claimed"].as<bool>()){
                if(!state.completed())return false;
                state.reward.claimed=true;
            }
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::expedition::quests
