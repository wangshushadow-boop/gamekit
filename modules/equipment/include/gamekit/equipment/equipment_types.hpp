#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace gamekit::equipment {
enum class ModifierOperation {add,multiply};
struct SlotRule {
    std::string name;
    std::vector<std::string> categories;
};
using Layout=std::vector<SlotRule>;
bool valid_layout(const Layout&);
struct EquipmentModifier {
    std::string attribute;
    ModifierOperation operation;
    float value;
};
// YAML 字段逐级同名，枚举名称与配置值一致。
struct EquipmentDefinition {
    std::uint32_t schema_version = 1;
    std::string id, item_definition_id;
    std::string slot;
    std::vector<EquipmentModifier> modifiers;
};
struct Equipped {
    uint64_t item=0;
    std::string definition;
    bool operator==(const Equipped&)const=default;
};
enum class EquipmentError : std::int32_t {
    none=0, invalid_argument=1, not_attached=4, already_attached=5,
    unknown_definition=6, duplicate_definition=7, invalid_item=8, incompatible_slot=9,
    slot_occupied=10, slot_empty=11, rejected=14, not_empty=15,
    parse_error=16, io_error=17, internal_error=18
};
template<class T> struct Result {
    EquipmentError error = EquipmentError::none;
    T value{};
    explicit operator bool() const noexcept { return error == EquipmentError::none; }
};
bool valid_definition(const EquipmentDefinition& definition);
}
