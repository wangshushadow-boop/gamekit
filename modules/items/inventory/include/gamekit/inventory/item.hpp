#pragma once

#include "types.hpp"
#include <atomic>
#include <string>

namespace gamekit::inventory {
// 与 YAML 逐级同名。
struct ItemDefinition {
    std::uint32_t schema_version = 1;
    std::string id, name, category;
    std::uint32_t max_stack = 1;
    std::uint32_t unit_weight_g = 0; // 单件重量，克
};
struct ItemInstance {
    ItemId id = 0;
    std::string definition_id;
    std::uint32_t quantity = 0;
    std::uint32_t slot_index = 0; // 容器内固定格子；删除其他物品不改变本格
    std::uint32_t locked_quantity = 0; // 已包含在 quantity 中

    std::uint32_t available_quantity() const noexcept { return quantity - locked_quantity; }
};
bool valid_definition(const ItemDefinition& definition);

// 独立库存可共用同一编号序列。仅发号是并发操作，不共享容器或物品记录。
class ItemIdSequence {
public:
    // 宿主存档及网络 JSON 可以精确表达的最大整数。
    static constexpr ItemId limit = 9007199254740991ULL;
    ItemId next() const noexcept { return next_.load(std::memory_order_relaxed); }
    bool initialize(ItemId first) noexcept;

private:
    friend class InventoryManager;
    ItemId reserve(ItemId count) noexcept;
    std::atomic<ItemId> next_{1};
};
}
