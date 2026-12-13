#include "nautilus/ecs/systems/quest_system.hpp"
#include "nautilus/ecs/systems/inventory_system.hpp"
#include "nautilus/rules/config_document.hpp"
#include <random>
#include <stdexcept>

namespace nautilus {
namespace {
const std::map<std::string,uint32_t> discovery_flags{
    {"berry",NAUTILUS_FOUND_BERRY},{"wood",NAUTILUS_FOUND_WOOD},{"stone",NAUTILUS_FOUND_STONE},
    {"rabbit",NAUTILUS_FOUND_RABBIT},{"beast",NAUTILUS_FOUND_BEAST},
    {"water",NAUTILUS_FOUND_WATER},{"mountain",NAUTILUS_FOUND_MOUNTAIN}
};
void fields(const YAML::Node& node,std::initializer_list<const char*> keys){
    if(!node.IsMap()||node.size()!=keys.size())throw std::invalid_argument("任务或掉落字段数量不符");
    for(auto key:keys)if(!node[key])throw std::invalid_argument(std::string("任务或掉落缺少字段 ")+key);
}
}

QuestSystem QuestSystem::load(const std::filesystem::path& root,const InventorySystem& inventory){
    QuestSystem result;
    for(const auto& row:load_section(root,"activities.loot")){
        fields(row,{"id","entries"});
        const auto id=row["id"].as<std::string>();
        auto& loot=result.loot_[id];
        const auto entries=row["entries"];
        if(!entries.IsSequence())throw std::invalid_argument("掉落表必须提供候选列表："+id);
        auto& group=loot.table.groups.emplace_back();
        for(const auto& entry:entries){
            fields(entry,{"item_definition_id","quantity","weight"});
            const auto item=entry["item_definition_id"].as<std::string>();
            if(!inventory.valid_item(item))throw std::invalid_argument("掉落表 "+id+" 引用未知物品 "+item);
            const auto quantity=entry["quantity"].as<uint32_t>();
            loot.items.push_back(item);
            // Loot 使用非零数值 ID，此处只在单次抽取中使用表内序号，存档仍保存物品定义 ID。
            group.push_back({{loot.items.size(),quantity,quantity},entry["weight"].as<uint32_t>()});
        }
        const double sample[]={0};
        if(!gamekit::loot::roll(loot.table,sample))throw std::invalid_argument("掉落表为空或数量、权重无效："+id);
    }
    for(const auto& row:load_section(root,"activities.quests")){
        fields(row,{"id","discoveries","loot_id"});
        const auto id=row["id"].as<std::string>();
        auto& quest=result.quests_[id];
        quest.loot_id=row["loot_id"].as<std::string>();
        if(!result.loot_.contains(quest.loot_id))throw std::invalid_argument("任务 "+id+" 引用未知掉落表 "+quest.loot_id);
        const auto discoveries=row["discoveries"];
        if(!discoveries.IsSequence()||!discoveries.size())throw std::invalid_argument("任务发现条件不能为空："+id);
        for(const auto& item:discoveries){
            const auto flag=discovery_flags.find(item.as<std::string>());
            if(flag==discovery_flags.end()||(quest.discoveries&flag->second))
                throw std::invalid_argument("任务图鉴条目无效或重复："+id);
            quest.discoveries|=flag->second;
        }
    }
    return result;
}

QuestReward QuestSystem::LootTable::roll(uint64_t character,const std::string& quest_id)const{
    // 角色和任务决定样本，不受场景顺序或其他角色抽取次数影响。
    std::vector<uint32_t> seed(quest_id.begin(),quest_id.end());
    seed.push_back(static_cast<uint32_t>(character));
    seed.push_back(static_cast<uint32_t>(character>>32));
    std::seed_seq sequence(seed.begin(),seed.end());
    std::mt19937_64 rng(sequence);
    const double sample[]={static_cast<double>(rng()>>11)*0x1.0p-53};
    const auto drops=gamekit::loot::roll(table,sample);
    if(!drops||drops->size()!=1)throw std::logic_error("任务掉落数量异常");
    const auto [id,quantity]=*drops->begin();
    return {items.at(id-1),quantity};
}

bool QuestSystem::valid(const QuestRewards& rewards,const InventorySystem& inventory)const{
    for(const auto& [id,reward]:rewards)
        if(!quests_.contains(id)||!reward.quantity||!inventory.valid_item(reward.item_definition_id))return false;
    return true;
}

bool QuestSystem::settle(CharacterState& character,InventorySystem& inventory)const{
    const auto found=character.collection.capture().found;
    const bool check=found!=character.checked_discoveries;
    const bool retry=character.blocked_bag_revision&&*character.blocked_bag_revision!=inventory.bag_revision(character.actor);
    if(!check&&!retry)return false;
    bool pending=false,new_pending=false;
    auto& rewards=character.quest_rewards;
    for(const auto& [id,quest]:quests_){
        auto it=rewards.find(id);
        const bool first_completion=it==rewards.end();
        if(first_completion){
            if(!check||!character.collection.contains(quest.discoveries))continue;
            it=rewards.emplace(id,loot_.at(quest.loot_id).roll(character.id,id)).first;
        }else if(it->second.claimed)continue;
        auto& reward=it->second;
        // 只有提交库存成功才能改变领取标记，改表和读档都不重抽待发奖励。
        if(first_completion||retry||!character.blocked_bag_revision)
            inventory.give(character.actor,reward.item_definition_id,reward.quantity,[&]{reward.claimed=true;return true;});
        if(!reward.claimed){
            pending=true;
            new_pending|=first_completion;
        }
    }
    character.checked_discoveries=found;
    if(pending)character.blocked_bag_revision=inventory.bag_revision(character.actor);
    else character.blocked_bag_revision.reset();
    return new_pending;
}
}
