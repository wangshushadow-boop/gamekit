#pragma once
#include "gamekit/equipment/equipment_manager.hpp"
#include <span>
#include "gamekit/character/character_manager.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include <unordered_map>

namespace gamekit::composition {
using equipment::EquipmentDefinition;
struct EquipmentLoadout {
    character::CharacterId character_id = 0;
    inventory::InventoryId inventory_id = 0;
    std::span<const equipment::Equipped> slots; // 只读借用，有效期至下一次写入
};
enum class EquipmentError : std::int32_t {
    none=0, invalid_argument=1, invalid_character=2, invalid_inventory=3,
    not_attached=4, already_attached=5, unknown_definition=6, duplicate_definition=7,
    invalid_item=8, incompatible_slot=9, slot_occupied=10, slot_empty=11,
    slots_full=12, weight_limit=13, character_rejected=14, not_empty=15,
    parse_error=16, io_error=17, internal_error=18
};
template<class T> struct Result {
    EquipmentError error = EquipmentError::none;
    T value{};
    explicit operator bool() const noexcept { return error == EquipmentError::none; }
};

// 组合现有管理器，不复制角色或物品权威数据。调用方保证依赖存活、串行调用。
class Loadouts {
public:
    Loadouts(character::CharacterManager& characters, inventory::InventoryManager& inventories)
        : characters_(characters), inventories_(inventories) {}
    Loadouts(const Loadouts&) = delete;
    Loadouts& operator=(const Loadouts&) = delete;
    [[nodiscard]] equipment::Layout config() const { return gear_.config(); }
    [[nodiscard]] auto config(const std::string& item_definition_id) const { return gear_.config(item_definition_id); }
    [[nodiscard]] EquipmentError validate_config(const equipment::Layout& layout) const;
    [[nodiscard]] EquipmentError apply_config(equipment::Layout layout);
    [[nodiscard]] EquipmentError validate_config(const EquipmentDefinition& definition) const;
    [[nodiscard]] EquipmentError apply_config(EquipmentDefinition definition);
    EquipmentError register_template(EquipmentDefinition definition);
    EquipmentError attach(character::CharacterId character_id, inventory::InventoryId inventory_id);
    EquipmentError detach(character::CharacterId character_id); // 必须先卸下全部装备
    Result<EquipmentLoadout> get_loadout(character::CharacterId character_id) const noexcept;
    EquipmentError equip(character::CharacterId character_id, std::uint32_t slot, inventory::ItemId item_id);
    EquipmentError unequip(character::CharacterId character_id, std::uint32_t slot);
    EquipmentError swap(character::CharacterId character_id, std::uint32_t slot, inventory::ItemId item_id);
    // 调用方校验容器属于角色；组合层协调属性和实例归属的提交。
    EquipmentError equip_from(character::CharacterId id,std::uint32_t slot,inventory::InventoryId bag,inventory::ItemId item);
    EquipmentError unequip_to(character::CharacterId id,std::uint32_t slot,inventory::InventoryId bag,std::uint32_t target=UINT32_MAX);
    bool empty() const noexcept { return loadouts_.empty(); }
private:
    bool update_modifiers(const EquipmentDefinition& next, bool validate_only) const;
    struct Binding { inventory::InventoryId bag; inventory::InventoryId storage_id = 0; };
    EquipmentError change(character::CharacterId id, std::uint32_t slot, inventory::ItemId incoming,
                          equipment::Operation operation,inventory::InventoryId bag=0,std::uint32_t target=UINT32_MAX);
    character::CharacterManager& characters_;
    inventory::InventoryManager& inventories_;
    equipment::EquipmentManager gear_;
    std::unordered_map<character::CharacterId,Binding> loadouts_;
};
}
