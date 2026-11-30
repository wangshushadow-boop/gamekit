#pragma once
#include "gamekit/character/character_types.hpp"
#include "gamekit/inventory/inventory_types.hpp"
#include <array>
#include <string>
#include <vector>

namespace gamekit::equipment {
enum class Slot : std::uint32_t { main_hand, off_hand, head, chest, legs, feet, ring, count };
inline constexpr auto slot_count = static_cast<std::size_t>(Slot::count);
struct EquipmentModifier {
    character::Attribute attribute;
    character::ModifierOperation operation;
    float value;
};
// YAML 字段逐级同名，枚举名称与配置值一致。
struct EquipmentDefinition {
    std::uint32_t schema_version = 1;
    std::string id, item_definition_id;
    Slot slot = Slot::main_hand;
    std::vector<EquipmentModifier> modifiers;
};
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
bool valid_definition(const EquipmentDefinition& definition);
}
