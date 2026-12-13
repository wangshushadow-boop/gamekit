#pragma once

#include "gamekit/objective/objective.hpp"
#include "gamekit/quest/quest.hpp"
#include "nautilus/business/expedition/exploration.hpp"
#include "nautilus/ecs/components/quest.hpp"
#include <set>

namespace gamekit::loot { struct Table; }

namespace nautilus::business::expedition::quests {

QuestReward roll_reward(uint64_t character,const std::string& quest_id,
                        const gamekit::loot::Table&,const std::vector<std::string>& items);

struct QuestView {
    uint64_t character,round,progress,target;
    bool completed,claimed;
    std::string item_definition_id;
    uint32_t quantity;
};
enum class Choice : uint32_t { accept=1,progress,claim,leave };

class Service {
public:
    std::vector<Choice> options(uint64_t character,uint64_t round)const;
    std::optional<QuestView> view(uint64_t character,uint64_t round)const;
    // 轮次、目标和奖品来自宿主的委托定义。每人同时只有一轮勘探可推进。
    bool accept(uint64_t character,uint64_t round,uint64_t target,QuestReward reward);
    // 只接收宿主转交的 M08 首次发现，重复事实不能跨轮再次计入。
    bool apply_fact(const exploration::Fact&);
    bool claim(uint64_t character,uint64_t round,const std::function<bool(const QuestReward&)>& deliver);
    bool references_character(uint64_t id)const{return journals_.contains(id);}
    bool valid_for(const std::function<bool(uint64_t)>& valid_character,const exploration::Service&,
                   const std::function<bool(const std::string&)>& valid_item)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);
private:
    struct Round {
        gamekit::objective::Counter objective;
        QuestReward reward;
        std::vector<uint64_t> facts;
    };
    struct Journal {
        gamekit::quest::Quest quest{0};
        std::map<uint64_t,Round> rounds;
    };
    std::map<uint64_t,Journal> journals_;
    std::set<uint64_t> counted_;
    uint32_t condition(uint64_t character,uint64_t round)const;
    bool record(uint64_t character,uint64_t fact_id);
};

} // namespace nautilus::business::expedition::quests
