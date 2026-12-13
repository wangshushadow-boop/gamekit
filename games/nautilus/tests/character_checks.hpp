#pragma once
#include "nautilus/game_host.hpp"
#include <set>
#include <stdexcept>

namespace nautilus::test {
#define CHECK_ASSET(expr) do{if(!(expr))throw std::runtime_error("角色资产不一致 " #expr);}while(false)
inline std::set<uint64_t> instances(const CharacterData& data){
    std::set<uint64_t> ids;
    for(const auto& row:data.stacks)CHECK_ASSET(row.item_id&&ids.insert(row.item_id).second);
    for(const auto& row:data.equipped)CHECK_ASSET(row.item_id&&ids.insert(row.item_id).second);
    return ids;
}
inline void same_assets(const CharacterData& a,const CharacterData& b){
    CHECK_ASSET(a.entity_id&&a.entity_id==b.entity_id);
    CHECK_ASSET(a.definition_id==b.definition_id&&a.faction==b.faction);
    CHECK_ASSET(a.hp==b.hp&&a.stamina==b.stamina&&a.gold==b.gold&&a.collection_mask==b.collection_mask);
    CHECK_ASSET(a.quest_rewards==b.quest_rewards);
    CHECK_ASSET(a.bag_names==b.bag_names&&a.bag_slots==b.bag_slots&&a.bag_weight_g==b.bag_weight_g);
    CHECK_ASSET(a.quickslots==b.quickslots&&instances(a)==instances(b));
    CHECK_ASSET(a.equipped.size()==b.equipped.size()&&a.stacks.size()==b.stacks.size());
    for(size_t i=0;i<a.equipped.size();++i){
        const auto& x=a.equipped[i];const auto& y=b.equipped[i];
        CHECK_ASSET(x.slot==y.slot&&x.item_id==y.item_id&&x.definition_id==y.definition_id);
    }
    for(size_t i=0;i<a.stacks.size();++i){
        const auto& x=a.stacks[i];const auto& y=b.stacks[i];
        CHECK_ASSET(x.bag_index==y.bag_index&&x.slot_index==y.slot_index&&x.quantity==y.quantity);
        CHECK_ASSET(x.item_id==y.item_id&&x.definition_id==y.definition_id);
    }
}
#undef CHECK_ASSET
}
