#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace gamekit::inventory {
using InventoryId = std::uint64_t;
using ItemId = std::uint64_t;

struct Presentation {
    std::string asset_id; // 美术资源 ID
};
// 与 YAML 逐级同名。
struct ItemDefinition {
    std::uint32_t schema_version = 1;
    std::string id, name, category;
    std::uint32_t max_stack = 1;
    std::uint32_t unit_weight_g = 0; // 单件重量，克
    Presentation presentation;
};
struct ItemInstance {
    ItemId id = 0;
    std::string definition_id;
    std::uint32_t quantity = 0;
    std::uint32_t slot_index = 0; // 容器内固定格子；删除其他物品不改变本格
};
struct InventorySnapshot {
    InventoryId id = 0;
    std::uint32_t max_slots = 0;
    std::uint64_t max_weight_g = 0;
    std::uint64_t weight_g = 0;
    std::vector<ItemInstance> items;
};
enum class InventoryError {
    none, invalid_argument, unknown_definition, duplicate_definition,
    invalid_inventory, invalid_item, insufficient_quantity, slots_full,
    weight_limit, incompatible_items, id_exhausted, not_empty, parse_error, io_error
};
template<class T> struct Result {
    InventoryError error = InventoryError::none;
    T value{};
    explicit operator bool() const noexcept { return error == InventoryError::none; }
};
bool valid_definition(const ItemDefinition& definition);
}
