#pragma once
#include "equipment_types.hpp"
#include "gamekit/character/character_manager.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include <unordered_map>

namespace gamekit::equipment {
// 组合现有管理器，不复制角色或物品权威数据。调用方保证依赖存活、串行调用。
class EquipmentManager {
public:
    EquipmentManager(character::CharacterManager& characters, inventory::InventoryManager& inventories)
        : characters_(characters), inventories_(inventories) {}
    EquipmentManager(const EquipmentManager&) = delete;
    EquipmentManager& operator=(const EquipmentManager&) = delete;
    EquipmentError replace_template(EquipmentDefinition definition,bool validate_only);
    EquipmentError register_template(EquipmentDefinition definition);
    EquipmentError attach(character::CharacterId character_id, inventory::InventoryId inventory_id);
    EquipmentError detach(character::CharacterId character_id); // 必须先卸下全部装备
    Result<EquipmentLoadout> get_loadout(character::CharacterId character_id) const;
    EquipmentError equip(character::CharacterId character_id, Slot slot, inventory::ItemId item_id);
    EquipmentError unequip(character::CharacterId character_id, Slot slot);
    EquipmentError swap(character::CharacterId character_id, Slot slot, inventory::ItemId item_id);
    // 调用方校验容器属于角色；装备模块仍原子提交属性和实例归属。
    EquipmentError equip_from(character::CharacterId id,Slot slot,inventory::InventoryId bag,inventory::ItemId item);
    EquipmentError unequip_to(character::CharacterId id,Slot slot,inventory::InventoryId bag,std::uint32_t target=UINT32_MAX);
    bool empty() const noexcept { return loadouts_.empty(); }
private:
    struct Loadout { EquipmentLoadout state; inventory::InventoryId storage_id = 0; };
    EquipmentError change(character::CharacterId id, Slot slot, inventory::ItemId incoming,
                          bool require_occupied,inventory::InventoryId bag=0,std::uint32_t target=UINT32_MAX);
    character::CharacterManager& characters_;
    inventory::InventoryManager& inventories_;
    std::unordered_map<std::string,EquipmentDefinition> definitions_; // 按 item_definition_id 索引
    std::unordered_map<character::CharacterId,Loadout> loadouts_;
};
}
