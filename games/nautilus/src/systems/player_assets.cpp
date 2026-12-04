#include "nautilus/systems/player_assets_system.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <unordered_map>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
namespace inv=gamekit::inventory;
namespace eq=gamekit::equipment;
// 玩家资产规则：初始发放、动作门禁、快捷栏与事件协调。
void PlayerAssetsSystem::validate_catalog()const{
    const auto starter=inventory_system_.gear_index(config_.starter_main_hand);
    require(starter>=0&&inventory_system_.gear_slot(starter)==gamekit::equipment::Slot::main_hand,"starter main hand catalog");
    const auto construction_tool=inventory_system_.gear_index(config_.home.construction_tool);
    require(construction_tool>=0 && inventory_system_.gear_slot(construction_tool)==eq::Slot::main_hand,
        "建造工具必须引用主手装备");
    const auto& tool_profile=weapon_system_.profile(construction_tool+1);
    require(!tool_profile.attack && !tool_profile.guard && !tool_profile.switch_animation.empty(), "建造工具需要换装动作并独占主手使用");
    std::array<bool,NAUTILUS_SLOT_COUNT> starter_slots{};
    // 装备槽只定义穿戴位置；两手均可提供配置声明的攻击或防御。
    for(uint32_t i=0;i<inventory_system_.gear_count();++i){
        const auto& p=weapon_system_.profile(i+1);
        const auto slot=inventory_system_.gear_slot(i);
        require(!p.attack||slot==eq::Slot::main_hand||slot==eq::Slot::off_hand,"attack requires held equipment");
        require(slot!=eq::Slot::main_hand||p.attack||p.guard||i==static_cast<uint32_t>(construction_tool),"main hand missing capability");
        require(!p.guard||slot==eq::Slot::main_hand||slot==eq::Slot::off_hand,"guard requires held equipment");
        require(!p.occupies_off_hand||slot==eq::Slot::main_hand,"off hand occupancy requires main hand");
        const auto& row=inventory_system_.catalog().at(i);
        if(row.starter_equip){const auto j=static_cast<size_t>(slot);require(!starter_slots[j]&&slot!=gamekit::equipment::Slot::main_hand,"starter slot conflict");starter_slots[j]=true;}
        const auto* moveset=ability_system_.moveset(weapon_system_.moveset_index(i+1));
        require(!moveset||moveset->hit_type!=HitType::sweep||!row.blade.empty(),"sweep blade profile");
    }
}
void PlayerAssetsSystem::grant_starter_items(){
    // 物资走现有背包接口，容量和重量约束仍然生效；失败时新宇宙构造失败。
    for(const auto& [name,count]:{std::pair{"nautilus_berry",config_.starter_berries},
        std::pair{"nautilus_seed",config_.starter_seeds},std::pair{"nautilus_wood",config_.starter_wood},
        std::pair{"nautilus_stone",config_.starter_stone},std::pair{config_.home.building(NAUTILUS_BENCH)->kit_item.c_str(),config_.starter_benches},
        std::pair{config_.home.building(NAUTILUS_CABIN)->kit_item.c_str(),config_.starter_cabins}})
        if(count)require(add_player(name,count)==inv::InventoryError::none,"starter inventory capacity");
    if(config_.starter_steel_tool)
        require(add_player("nautilus_steel_tool",config_.starter_steel_tool)==inv::InventoryError::none,"starter tool capacity");
    if(config_.starter_gear){
        // 初始物资与穿戴由目录声明，不依赖固定装备区间。
        for(uint32_t i=0;i<inventory_system_.gear_count();++i){
            const auto& row=inventory_system_.catalog().at(i);
            if(row.starter)require(add_player(row.definition_id,config_.starter_gear)==inv::InventoryError::none,"starter gear capacity");
        }
        for(uint32_t i=0;i<inventory_system_.gear_count();++i)
            if(inventory_system_.catalog().at(i).starter_equip)require(equip_definition(i),"starter gear equip");
    }
    // 新家园默认主手由配置决定。已发放的剑直接装备，普通工具原实例回到背包。
    // 即使关闭额外装备套装，也保证指定的初始主手存在且不重复发放。
    const int main=inventory_system_.gear_index(config_.starter_main_hand);
    require(main>=0&&inventory_system_.gear_slot(main)==eq::Slot::main_hand,"starter main hand");
    if(!equip_definition(static_cast<uint32_t>(main))){
        require(add_player(config_.starter_main_hand,1)==inv::InventoryError::none,"starter main hand item");
        require(equip_definition(static_cast<uint32_t>(main)),"starter main hand equip");
    }
}

// 仅负责动作门禁、跨系统通知与快捷栏失效，不直接访问物品容器。
uint32_t PlayerAssetsSystem::player_item_count(std::string_view definition) const{return inventory_system_.player_item_count(definition);}
inv::InventoryError PlayerAssetsSystem::add_player(std::string_view item,uint32_t quantity){return inventory_system_.add_player(item,quantity);}
uint32_t PlayerAssetsSystem::berries() const{return player_item_count("nautilus_berry");}
bool PlayerAssetsSystem::add_berry(uint32_t quantity){return add_player("nautilus_berry",quantity)==inv::InventoryError::none;}
bool PlayerAssetsSystem::take_item(std::string_view definition,uint32_t quantity){
    if(!inventory_system_.take_item(definition,quantity))return false;
    if(inventory_system_.gear_index(definition)<0)return true; // 原料和消耗品不会被绑定到武器格
    // 消费可能删除一个具体实例；只清理不再拥有的实例，不影响同定义其他武器。
    for(auto& item:quickslots_)if(item&&!inventory_system_.player_item_gear(item))item=0;
    if(player_actor().pending_item&&!inventory_system_.player_item_gear(player_actor().pending_item))player_actor().pending_item=0;
    return true;
}
bool PlayerAssetsSystem::take_berry(){return take_item("nautilus_berry");}
bool PlayerAssetsSystem::gear_info(uint32_t gear,nautilus_gear_info& out) const{
    if(!gear||gear>inventory_system_.gear_count())return false;
    const auto& row=inventory_system_.catalog().at(gear-1);
    out={};
    out.slot=static_cast<uint32_t>(inventory_system_.gear_slot(gear-1));
    out.projectile=weapon_system_.projectile(gear);
    out.guard=weapon_system_.can_guard(gear);
    out.attack=weapon_system_.moveset_index(gear)!=0;
    const auto& profile=weapon_system_.profile(gear);
    out.attack_socket=profile.attack?static_cast<uint32_t>(profile.attack->socket):0;
    out.occupies_off_hand=profile.occupies_off_hand;
    out.gather=weapon_system_.gathers(gear,ability_system_);
    out.heavy=ability_system_.resolve(NAUTILUS_PLAYER,weapon_system_.moveset_index(gear),true).attack!=nullptr;
    const auto copy=[](auto& to,std::string_view from){if(from.size()>=sizeof(to))throw std::runtime_error("gear text too long");std::copy(from.begin(),from.end(),to);};
    copy(out.definition_id,row.definition_id);copy(out.name,inventory_system_.gear_display_name(gear-1));
    copy(out.visual,row.visual);copy(out.icon,row.icon);copy(out.blade,row.blade);
    return true;
}
uint32_t PlayerAssetsSystem::equipment_mask() const noexcept{return inventory_system_.equipment_mask();}
nautilus_shop_state PlayerAssetsSystem::shop(bool near_shop) const{
    return economy_system_.shop(inventory_system_,near_shop);
}
void PlayerAssetsSystem::trade(uint32_t action,bool near_shop){
    if(!near_shop){say(NAUTILUS_SHOP_FAR);return;}
    say(economy_system_.trade(inventory_system_,action));
}
nautilus_error PlayerAssetsSystem::equip_item(uint64_t item_id,int32_t target_slot){
    if(action_system_.attack_remaining(player_actor())>0||action_system_.dodge_elapsed(player_actor())>=0||switching())return NAUTILUS_DENIED;
    const auto result=equip_bag_item(item_id,target_slot);
    if(result==NAUTILUS_OK)player_actor().pending_item=0;
    return result;
}

nautilus_error PlayerAssetsSystem::equip_bag_item(uint64_t item_id,int32_t target_slot){
    const auto result=inventory_system_.equip_bag_item(actors_[0].id,item_id,target_slot);
    if(result==NAUTILUS_OK)say(NAUTILUS_TOOL_EQUIPPED);
    return result;
}
nautilus_error PlayerAssetsSystem::unequip_slot(uint32_t slot,int32_t bag,uint32_t cell){
    if(!inventory_system_.valid_unequip_arguments(slot,bag,cell))return NAUTILUS_INVALID_ARGUMENT;
    if(!inventory_system_.worn(slot)||action_system_.attack_remaining(player_actor())>0||switching()||action_system_.dodge_elapsed(player_actor())>=0)return NAUTILUS_DENIED;
    bool swapped=false;
    const auto result=inventory_system_.unequip_slot(actors_[0].id,slot,bag,cell,swapped);
    if(result==NAUTILUS_OK){
        if(swapped)say(NAUTILUS_TOOL_EQUIPPED);
        player_actor().pending_item=0;
    }
    return result;
}
nautilus_error PlayerAssetsSystem::move_item(uint64_t id,uint32_t bag,uint32_t cell){return inventory_system_.move_item(id,bag,cell);}
nautilus_error PlayerAssetsSystem::rename_bag(uint32_t bag,std::string_view name){return inventory_system_.rename_bag(bag,name);}
bool PlayerAssetsSystem::equip_definition(uint32_t gear){
    bool changed=false;
    const bool result=inventory_system_.equip_definition(actors_[0].id,gear,changed);
    if(changed)say(NAUTILUS_TOOL_EQUIPPED);
    return result;
}
void PlayerAssetsSystem::equip_tool(bool steel){
    // 快捷装备命令与背包装备接口一致：攻击中禁止换武器，避免动画与伤害不匹配。
    if(action_system_.attack_remaining(player_actor())>0||switching()||action_system_.dodge_elapsed(player_actor())>=0){say(NAUTILUS_TRADE_REJECTED);return;}
    player_actor().pending_item=0;
    if(!equip_definition(static_cast<uint32_t>(inventory_system_.gear_index(steel?"nautilus_steel_tool":"nautilus_tool"))))say(NAUTILUS_TRADE_REJECTED);
    else say(NAUTILUS_TOOL_EQUIPPED);
}

bool PlayerAssetsSystem::restore_bags(const PlayerData& player){
    uint32_t equipped_count=0;
    std::unordered_map<uint64_t,uint64_t> ids;
    if(!inventory_system_.restore_bags(actors_[0].id,player,equipped_count,&ids))return false;
    quickslots_.fill(0);player_actor().pending_item=0;
    for(size_t i=0;i<player.quickslots.size();++i){
        const auto saved=player.quickslots[i];
        if(!saved)continue;
        const auto found=ids.find(saved);
        if(found==ids.end()||std::find(quickslots_.begin(),quickslots_.end(),found->second)!=quickslots_.end()||
           bind_quickslot_item(static_cast<uint32_t>(i),found->second)!=NAUTILUS_OK)return false;
    }
    for(uint32_t i=0;i<equipped_count;++i)say(NAUTILUS_TOOL_EQUIPPED);
    return true;
}
}
