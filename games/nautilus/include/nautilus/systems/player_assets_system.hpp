#pragma once
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/economy_system.hpp"
#include "nautilus/core/message_sink.hpp"
#include <array>
namespace nautilus {
// 玩家资产应用层：持有快捷栏、只读库存缓存、发放与装备门禁；物品权威仍在 InventorySystem。
class PlayerAssetsSystem {
public:
    PlayerAssetsSystem(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        InventorySystem& inventory,EconomySystem& economy,ActionSystem& actions,const WeaponSystem& weapons,
        const AbilitySystem& abilities,MessageSink messages={})
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),economy_system_(economy),
         action_system_(actions),weapon_system_(weapons),ability_system_(abilities),messages_(messages){}
    void validate_catalog()const;
    bool grant_starter_items(ActorId actor);
    bool equip_starter_main_hand(ActorId actor);
    uint32_t player_item_count(std::string_view definition)const;
    gamekit::inventory::InventoryError add_player(std::string_view item,uint32_t quantity);
    auto owned_count(ActorId actor,std::string_view item)const{return inventory_system_.owned_count(actor,item);}
    bool consume_one(ActorId actor,std::string_view item){return inventory_system_.consume_one(actor,item);}
    auto give(ActorId actor,std::string_view item){return inventory_system_.give(actor,item);}
    uint32_t berries()const;
    bool add_berry(uint32_t quantity=1);
    bool take_berry();
    bool take_item(ActorId actor,std::string_view definition,uint32_t quantity=1);
    bool take_item(std::string_view definition,uint32_t quantity=1){return take_item(player_actor().id,definition,quantity);}
    nautilus_error use_healing_pill(const ActorRuntime& player);
    nautilus_error transfer_warehouse(ActorId actor,uint64_t building_id,bool deposit,uint64_t item_id,uint32_t quantity);
    auto warehouse_items(uint64_t id)const{return inventory_system_.warehouse_items(id);}
    auto capture_warehouse(uint64_t id) const{return inventory_system_.capture_warehouse(id);}
    auto warehouse_used_slots(uint64_t id) const{return inventory_system_.warehouse_used_slots(id);}
    bool restore_warehouse(const SavedFacility& facility){return inventory_system_.restore_warehouse(facility);}
    void erase_warehouse(uint64_t id){inventory_system_.erase_warehouse(id);}
    bool gear_info(uint32_t gear,nautilus_gear_info& out)const;
    uint32_t equipment_mask()const noexcept;
    nautilus_shop_state shop(bool near_shop)const;
    void trade(uint32_t action,bool near_shop);
    uint32_t craft(ActorId actor,uint32_t wood,uint32_t stone,std::string_view product){return inventory_system_.craft(actor,wood,stone,product);}
    nautilus_error equip_item(ActorRuntime& actor,uint64_t item_id,int32_t target_slot);
    nautilus_error unequip_slot(ActorRuntime& actor,uint32_t slot,int32_t bag,uint32_t cell);
    nautilus_error rename_bag(uint32_t bag,std::string_view name);
    bool equip_definition(uint32_t gear);
    void equip_tool(ActorRuntime& actor,bool steel=true);
    bool restore_bags(const PlayerData& player);
    nautilus_instance_quickbar instance_quickbar()const;
    nautilus_quickbar quickbar()const;
    nautilus_error bind_quickslot(uint32_t slot,uint32_t gear);
    nautilus_error bind_quickslot_item(uint32_t slot,uint64_t item);
    nautilus_error swap_quickslots(uint32_t first,uint32_t second);
    void select_quickslot(ActorRuntime& actor,uint32_t index);
    void select_quickslot(uint32_t index){select_quickslot(player_actor(),index);}
    nautilus_error bind_quickslot_item(ActorRuntime& actor,uint32_t slot,uint64_t item);
    const auto& quickslots()const noexcept{return player_actor().quickslots;}
    nautilus_player_attributes attributes_for(const ActorRuntime& actor)const;
    nautilus_player_attributes player_attributes()const{return attributes_for(player_actor());}
    const PlayerInventoryView& player_inventory_view()const;
    PlayerInventoryView player_inventory()const;
private:
    ActorRuntime& player_actor()noexcept{return actors_.player();}
    const ActorRuntime& player_actor()const noexcept{return actors_.player();}
    bool switching()const noexcept{return action_system_.switch_phase(player_actor())>=0;}
    uint64_t inventory_revision()const noexcept{return inventory_system_.revision();}
    void say(uint32_t message){messages_.say(message);}
    const Config& config_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    InventorySystem& inventory_system_;
    EconomySystem& economy_system_;
    ActionSystem& action_system_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    MessageSink messages_;
    mutable PlayerInventoryView inventory_view_cache_;
    mutable uint64_t inventory_cache_revision_=0,inventory_cache_gold_=0,inventory_cache_actor_=0;
};
}
