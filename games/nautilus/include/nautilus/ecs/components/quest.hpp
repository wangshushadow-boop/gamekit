#pragma once
#include <cstdint>
#include <map>
#include <string>

namespace nautilus {
// 按稳定任务 ID 记账。完成时冻结奖品，入包时在库存事务内标为已领取。
struct QuestReward {
    std::string item_definition_id;
    uint32_t quantity;
    bool claimed=false;
    bool operator==(const QuestReward&)const=default;
};
using QuestRewards=std::map<std::string,QuestReward>;
}
