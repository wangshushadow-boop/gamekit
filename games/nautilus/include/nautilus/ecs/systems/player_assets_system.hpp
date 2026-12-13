#pragma once
#include "nautilus/ecs/systems/action_system.hpp"
#include "nautilus/ecs/systems/economy_system.hpp"
#include "nautilus/core/message_sink.hpp"
#include <array>
namespace nautilus {
// 玩家资产应用层：持有快捷栏、只读库存缓存、发放与装备门禁；物品权威仍在 InventorySystem。
class PlayerAssetsSystem {
public:
    PlayerAssetsSystem(const Config& config,ActorWorld& actors,gamekit::character::CharacterManager& characters,
        InventorySystem& inventory,EconomySystem& economy,ActionSystem& actions,const WeaponSystem& weapons,
        const AbilitySystem& abilities,MessageSink messages={})
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),economy_system_(economy),
         action_system_(actions),weapon_system_(weapons),ability_system_(abilities),messages_(messages){}
    void validate_catalog()const;
    bool valid_item(std::string_view id)const{return inventory_system_.valid_item(id);}
    auto owned_count(ActorId actor,std::string_view item)const{return inventory_system_.owned_count(actor,item);}
    bool consume_one(ActorId actor,std::string_view item){return inventory_system_.consume_one(actor,item);}
    auto give(ActorId actor,std::string_view item,uint32_t quantity=1,const gamekit::inventory::Commit& commit=[] {return true;}){return inventory_system_.give(actor,item,quantity,commit);}
    bool take_item(ActorId actor,std::string_view definition,uint32_t quantity=1,const gamekit::inventory::Commit& commit=[] {return true;});
    bool has_materials(ActorId actor,std::span<const business::simulation::items::Material> materials)const{return inventory_system_.has_materials(actor,materials);}
    bool consume_materials(ActorId actor,std::span<const business::simulation::items::Material> materials){return inventory_system_.consume_materials(actor,materials);}
    nautilus_error use_healing_pill(const ActorRuntime& player);
    nautilus_error transfer_warehouse(ActorId actor,uint64_t building_id,bool deposit,uint64_t item_id,uint32_t quantity,const WarehouseDefinition&,uint32_t level);
    auto warehouse_items(uint64_t id)const{return inventory_system_.warehouse_items(id);}
    auto capture_warehouse(uint64_t id) const{return inventory_system_.capture_warehouse(id);}
    auto warehouse_used_slots(uint64_t id) const{return inventory_system_.warehouse_used_slots(id);}
    bool restore_warehouse(const SavedFacility& facility,const WarehouseDefinition& storage,uint32_t level){return inventory_system_.restore_warehouse(facility,storage,level);}
    void erase_warehouse(uint64_t id){inventory_system_.erase_warehouse(id);}
    bool gear_info(uint32_t gear,nautilus_gear_info& out)const;
    uint32_t craft(ActorId actor,const gamekit::production::ProductionPlan& plan){return inventory_system_.craft(actor,plan);}
    nautilus_error equip_item(ActorRuntime& actor,uint64_t item_id,int32_t target_slot);
    nautilus_error unequip_slot(ActorRuntime& actor,uint32_t slot,int32_t bag,uint32_t cell);
    void equip_tool(ActorRuntime& actor,bool steel=true);
    nautilus_instance_quickbar instance_quickbar(const ActorRuntime& actor)const;
    nautilus_quickbar quickbar(const ActorRuntime& actor)const;
    nautilus_error bind_quickslot(ActorRuntime& actor,uint32_t slot,uint32_t gear);
    nautilus_error swap_quickslots(ActorRuntime& actor,uint32_t first,uint32_t second);
    nautilus_error bind_quickslot_item(ActorRuntime& actor,uint32_t slot,uint64_t item);
    nautilus_player_attributes attributes_for(const ActorRuntime& actor)const;
    const PlayerInventoryView& inventory_view_for(const ActorRuntime& actor)const;
private:
    bool equipment_locked(const ActorRuntime& actor)const noexcept;
    uint64_t inventory_revision()const noexcept{return inventory_system_.revision();}
    void say(uint32_t message){messages_.say(message);}
    const Config& config_;
    ActorWorld& actors_;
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
