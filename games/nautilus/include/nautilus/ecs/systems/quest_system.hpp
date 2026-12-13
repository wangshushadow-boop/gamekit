#pragma once
#include "gamekit/loot/loot.hpp"
#include "nautilus/ecs/components/character.hpp"
#include <filesystem>
#include <vector>

namespace nautilus {
class InventorySystem;
class QuestSystem {
public:
    static QuestSystem load(const std::filesystem::path& root,const InventorySystem& inventory);
    bool valid(const QuestRewards& rewards,const InventorySystem& inventory)const;
    // 返回本次是否新增了待发奖励，已入包的奖励由库存事务记录。
    bool settle(CharacterState& character,InventorySystem& inventory)const;
    std::map<std::string,uint64_t> requirements()const{
        std::map<std::string,uint64_t> out;
        for(const auto& [id,quest]:quests_)out.emplace(id,quest.discoveries);
        return out;
    }
private:
    struct LootTable {
        gamekit::loot::Table table;
        std::vector<std::string> items;
        QuestReward roll(uint64_t character,const std::string& quest_id)const;
    };
    struct Quest {
        uint64_t discoveries=0;
        std::string loot_id;
    };
    std::map<std::string,LootTable> loot_;
    std::map<std::string,Quest> quests_;
};
}
