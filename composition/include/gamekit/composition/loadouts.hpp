#pragma once
#include "gamekit/equipment/equipment_manager.hpp"
#include <array>
#include "gamekit/character/character_manager.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include <unordered_map>

namespace gamekit::composition {
using equipment::EquipmentDefinition;
// 七槽只属于示例和 Nautilus 的面板协议。
enum class Slot : std::uint32_t { main_hand, off_hand, head, chest, legs, feet, ring, count };
inline constexpr auto slot_count = static_cast<std::size_t>(Slot::count);
struct EquipmentLoadout {
    character::CharacterId character_id = 0;
    inventory::InventoryId inventory_id = 0;
    std::array<inventory::ItemId,slot_count> items{}; // 0 表示空槽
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
        : characters_(characters), inventories_(inventories) {configure_default();}
    Loadouts(const Loadouts&) = delete;
    Loadouts& operator=(const Loadouts&) = delete;
    static Slot slot(std::string_view name);
    bool configure(equipment::Layout layout,bool validate_only=false);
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
    struct Loadout { inventory::InventoryId bag; inventory::InventoryId storage_id = 0; };
    EquipmentError change(character::CharacterId id, Slot slot, inventory::ItemId incoming,
                          bool require_occupied,inventory::InventoryId bag=0,std::uint32_t target=UINT32_MAX);
    character::CharacterManager& characters_;
    inventory::InventoryManager& inventories_;
    void configure_default();
    equipment::EquipmentManager gear_;
    std::unordered_map<character::CharacterId,Loadout> loadouts_;
};
}
