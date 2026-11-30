#pragma once
#include "inventory_types.hpp"
#include <string_view>
#include <unordered_map>

namespace gamekit::inventory {
// 拥有物品实例与唯一归属；不依赖角色或装备。调用者串行调用。
class InventoryManager {
public:
    InventoryError register_template(ItemDefinition definition);
    Result<ItemDefinition> get_definition(std::string_view definition_id) const;
    Result<InventoryId> create(std::uint32_t max_slots, std::uint64_t max_weight_g);
    InventoryError destroy(InventoryId inventory_id); // 仅允许空背包
    Result<InventorySnapshot> get_snapshot(InventoryId inventory_id) const;
    InventoryError add(InventoryId inventory_id, std::string_view definition_id, std::uint32_t quantity);
    InventoryError remove(InventoryId inventory_id, ItemId item_id, std::uint32_t quantity);
    Result<ItemId> split(InventoryId inventory_id, ItemId item_id, std::uint32_t quantity);
    InventoryError merge(InventoryId inventory_id, ItemId source_id, ItemId target_id);
    Result<ItemId> transfer(InventoryId source_id, InventoryId target_id, ItemId item_id, std::uint32_t quantity);
private:
    std::unordered_map<std::string, ItemDefinition> definitions_;
    std::unordered_map<InventoryId, InventorySnapshot> inventories_;
    InventoryId next_inventory_id_ = 1;
    ItemId next_item_id_ = 1;
};
}
