#pragma once

#include "container.hpp"
#include <unordered_map>
#include <unordered_set>

namespace gamekit::inventory {
// 完整恢复数据。物品定义由宿主预先注册。
struct InventoryState {
    std::unordered_map<InventoryId, InventorySnapshot> containers;
    std::unordered_set<InventoryId> reserved, claimed;
    InventoryId next_container = 1;
    ItemId next_item = 1;
};
}
