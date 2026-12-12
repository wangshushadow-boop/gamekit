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
// 玩家资产规则：初始发放、动作门禁、快捷栏与事件协调。
void PlayerAssetsSystem::validate_catalog()const{
    const auto starter=inventory_system_.gear_index(config_.starter_main_hand);
    require(starter>=0&&inventory_system_.gear_slot(starter)==gamekit::composition::Slot::main_hand,"starter main hand catalog");
    const auto construction_tool=inventory_system_.gear_index(config_.home.construction_tool);
    require(construction_tool>=0 && inventory_system_.gear_slot(construction_tool)==gamekit::composition::Slot::main_hand,
        "建造工具必须引用主手装备");
    const auto& tool_profile=weapon_system_.profile(construction_tool+1);
    require(!tool_profile.attack && !tool_profile.guard && !tool_profile.switch_animation.empty(), "建造工具需要换装动作并独占主手使用");
    std::array<bool,NAUTILUS_SLOT_COUNT> starter_slots{};
    // 装备槽只定义穿戴位置；两手均可提供配置声明的攻击或防御。
    for(uint32_t i=0;i<inventory_system_.gear_count();++i){
        const auto& p=weapon_system_.profile(i+1);
        const auto slot=inventory_system_.gear_slot(i);
        require(!p.attack||slot==gamekit::composition::Slot::main_hand||slot==gamekit::composition::Slot::off_hand,"attack requires held equipment");
        require(slot!=gamekit::composition::Slot::main_hand||p.attack||p.guard||i==static_cast<uint32_t>(construction_tool),"main hand missing capability");
        require(!p.guard||slot==gamekit::composition::Slot::main_hand||slot==gamekit::composition::Slot::off_hand,"guard requires held equipment");
        require(!p.occupies_off_hand||slot==gamekit::composition::Slot::main_hand,"off hand occupancy requires main hand");
        const auto& row=inventory_system_.catalog().at(i);
        if(row.starter_equip){const auto j=static_cast<size_t>(slot);require(!starter_slots[j],"starter slot conflict");starter_slots[j]=true;}
        const auto* moveset=ability_system_.moveset(weapon_system_.moveset_index(i+1));
        require(!moveset||moveset->hit_type!=HitType::sweep||!row.blade.empty(),"sweep blade profile");
    }
}
// 仅负责动作门禁、跨系统通知与快捷栏失效，不直接访问物品容器。
bool PlayerAssetsSystem::take_item(ActorId actor,std::string_view definition,uint32_t quantity){
    if(!inventory_system_.take_item(actor,definition,quantity))return false;
    if(inventory_system_.gear_index(definition)<0)return true;
    if(const auto index=actors_.index_of(actor)){
        auto& player=actors_[*index];
        for(auto& item:player.quickslots())if(item&&!inventory_system_.item_gear_for(actor,item))item=0;
        if(player.pending_item&&!inventory_system_.item_gear_for(actor,player.pending_item))player.pending_item=0;
    }
    return true;
}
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
nautilus_error PlayerAssetsSystem::equip_item(ActorRuntime& actor,uint64_t item_id,int32_t target_slot){
    if(action_system_.attack_remaining(actor)>0||action_system_.dodge_elapsed(actor)>=0||action_system_.switch_phase(actor)>=0)return NAUTILUS_DENIED;
    const auto result=inventory_system_.equip_bag_item(actor.id,item_id,target_slot);
    if(result==NAUTILUS_OK){
        actor.pending_item=0;
        if(actor.controller().session!=0)say(NAUTILUS_TOOL_EQUIPPED);
    }
    return result;
}
nautilus_error PlayerAssetsSystem::unequip_slot(ActorRuntime& actor,uint32_t slot,int32_t bag,uint32_t cell){
    if(!inventory_system_.valid_unequip_arguments(actor.id,slot,bag,cell))return NAUTILUS_INVALID_ARGUMENT;
    if(action_system_.attack_remaining(actor)>0||action_system_.switch_phase(actor)>=0||action_system_.dodge_elapsed(actor)>=0)return NAUTILUS_DENIED;
    bool swapped=false;
    const auto result=inventory_system_.unequip_slot(actor.id,slot,bag,cell,swapped);
    if(result==NAUTILUS_OK){
        if(swapped&&actor.controller().session!=0)say(NAUTILUS_TOOL_EQUIPPED);
        actor.pending_item=0;
    }
    return result;
}
void PlayerAssetsSystem::equip_tool(ActorRuntime& actor,bool steel){
    if(action_system_.attack_remaining(actor)>0||action_system_.switch_phase(actor)>=0||action_system_.dodge_elapsed(actor)>=0){say(NAUTILUS_TRADE_REJECTED);return;}
    actor.pending_item=0;
    bool changed=false;
    if(!inventory_system_.equip_definition(actor.id,static_cast<uint32_t>(inventory_system_.gear_index(steel?"nautilus_steel_tool":"nautilus_tool")),changed))say(NAUTILUS_TRADE_REJECTED);
    else say(NAUTILUS_TOOL_EQUIPPED);
}


}
