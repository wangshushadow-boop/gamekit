#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
namespace inv=gamekit::inventory;
namespace eq=gamekit::equipment;
// 玩家资产规则：初始发放、动作门禁、快捷栏与事件协调。
void Game::grant_starter_items(){
    // 物资走现有背包接口，容量和重量约束仍然生效；失败时新宇宙构造失败。
    for(const auto& [name,count]:{std::pair{"nautilus_berry",config_.starter_berries},
        std::pair{"nautilus_seed",config_.starter_seeds},std::pair{"nautilus_wood",config_.starter_wood},
        std::pair{"nautilus_stone",config_.starter_stone},std::pair{"nautilus_bench",config_.starter_benches},
        std::pair{"nautilus_cabin",config_.starter_cabins}})
        if(count)require(add_player(name,count)==inv::InventoryError::none,"starter inventory capacity");
    if(config_.starter_steel_tool)
        require(add_player("nautilus_steel_tool",config_.starter_steel_tool)==inv::InventoryError::none,"starter tool capacity");
    if(config_.starter_gear){
        // 全套装备发放后穿戴六个非主手槽；其余备用装备留在背包。
        for(uint32_t i=NAUTILUS_GEAR_SWORD;i<NAUTILUS_GEAR_COUNT;++i)
            require(add_player(InventorySystem::gear_names[i],config_.starter_gear)==inv::InventoryError::none,"starter gear capacity");
        for(uint32_t i=NAUTILUS_GEAR_SHIELD;i<=NAUTILUS_GEAR_RING;++i)
            require(equip_definition(i),"starter gear equip");
    }
    // 新家园默认主手由配置决定。已发放的剑直接装备，普通工具原实例回到背包。
    // 即使关闭额外装备套装，也保证指定的初始主手存在且不重复发放。
    const int main=InventorySystem::gear_index(config_.starter_main_hand);
    require(main>=0&&inventory_system_.gear_slot(main)==eq::Slot::main_hand,"starter main hand");
    if(!equip_definition(static_cast<uint32_t>(main))){
        require(add_player(config_.starter_main_hand,1)==inv::InventoryError::none,"starter main hand item");
        require(equip_definition(static_cast<uint32_t>(main)),"starter main hand equip");
    }
}

// 仅负责动作门禁、跨系统通知与快捷栏失效，不直接访问物品容器。
uint32_t Game::player_item_count(std::string_view definition) const{return inventory_system_.player_item_count(definition);}
inv::InventoryError Game::add_player(std::string_view item,uint32_t quantity){return inventory_system_.add_player(item,quantity);}
uint32_t Game::berries() const{return player_item_count("nautilus_berry");}
bool Game::add_berry(uint32_t quantity){return add_player("nautilus_berry",quantity)==inv::InventoryError::none;}
bool Game::take_item(std::string_view definition){
    if(!inventory_system_.take_item(definition))return false;
    const int gear=InventorySystem::gear_index(definition);
    if(gear>=0&&!(owned_gear_mask()&(1u<<gear))){
        const auto removed=static_cast<uint32_t>(gear+1);
        std::replace(quickslots_.begin(),quickslots_.end(),removed,0u);
        if(desired_gear_==removed)desired_gear_=0;
    }
    return true;
}
bool Game::take_berry(){return take_item("nautilus_berry");}
uint32_t Game::equipment_mask() const noexcept{return inventory_system_.equipment_mask();}
uint32_t Game::owned_gear_mask() const{return inventory_system_.owned_gear_mask();}
nautilus_shop_state Game::shop() const{
    return economy_system_.shop(inventory_system_,distance(actors_[0].pose.p,home_)<=config_.shop_reach);
}
void Game::trade(uint32_t action){
    if(distance(actors_[0].pose.p,home_)>config_.shop_reach){say(NAUTILUS_SHOP_FAR);return;}
    say(economy_system_.trade(inventory_system_,action));
}
nautilus_error Game::equip_item(uint64_t item_id,int32_t target_slot){
    if(action_system_.attack_remaining()>0||action_system_.dodge_elapsed()>=0||switching())return NAUTILUS_DENIED;
    const auto result=equip_bag_item(item_id,target_slot);
    if(result==NAUTILUS_OK)desired_gear_=0;
    return result;
}

nautilus_error Game::equip_bag_item(uint64_t item_id,int32_t target_slot){
    const auto result=inventory_system_.equip_bag_item(actors_[0].id,item_id,target_slot);
    if(result==NAUTILUS_OK)say(NAUTILUS_TOOL_EQUIPPED);
    return result;
}
nautilus_error Game::unequip_slot(uint32_t slot,int32_t bag,uint32_t cell){
    if(!inventory_system_.valid_unequip_arguments(slot,bag,cell))return NAUTILUS_INVALID_ARGUMENT;
    if(!inventory_system_.worn(slot)||action_system_.attack_remaining()>0||switching()||action_system_.dodge_elapsed()>=0)return NAUTILUS_DENIED;
    bool swapped=false;
    const auto result=inventory_system_.unequip_slot(actors_[0].id,slot,bag,cell,swapped);
    if(result==NAUTILUS_OK){
        if(swapped)say(NAUTILUS_TOOL_EQUIPPED);
        desired_gear_=0;
    }
    return result;
}
nautilus_error Game::move_item(uint64_t id,uint32_t bag,uint32_t cell){return inventory_system_.move_item(id,bag,cell);}
nautilus_error Game::rename_bag(uint32_t bag,std::string_view name){return inventory_system_.rename_bag(bag,name);}
bool Game::equip_definition(uint32_t gear){
    bool changed=false;
    const bool result=inventory_system_.equip_definition(actors_[0].id,gear,changed);
    if(changed)say(NAUTILUS_TOOL_EQUIPPED);
    return result;
}
void Game::equip_tool(bool steel){
    // 快捷装备命令与背包装备接口一致：攻击中禁止换武器，避免动画与伤害不匹配。
    if(action_system_.attack_remaining()>0||switching()||action_system_.dodge_elapsed()>=0){say(NAUTILUS_TRADE_REJECTED);return;}
    desired_gear_=0;
    if(!equip_definition(steel?NAUTILUS_GEAR_STEEL:NAUTILUS_GEAR_TOOL))say(NAUTILUS_TRADE_REJECTED);
    else say(NAUTILUS_TOOL_EQUIPPED);
}

bool Game::restore_bags(const PlayerData& player){
    uint32_t equipped_count=0;
    if(!inventory_system_.restore_bags(actors_[0].id,player,equipped_count))return false;
    desired_gear_=0;
    for(uint32_t i=0;i<equipped_count;++i)say(NAUTILUS_TOOL_EQUIPPED);
    return true;
}
}
