#pragma once

#include "container.hpp"
#include <unordered_map>
#include <unordered_set>

namespace gamekit::inventory {
struct Allocation {
    ItemId item;
    std::uint32_t quantity;
};

struct Reservation {
    InventoryId source = 0;
    std::string definition_id;
    std::uint32_t quantity = 0;
    std::uint32_t remaining = 0;
    std::vector<Allocation> allocations;
};

// 完整恢复数据。物品定义由宿主预先注册。
struct InventoryState {
    std::unordered_map<InventoryId, InventorySnapshot> containers;
    std::unordered_set<InventoryId> reserved, claimed;
    InventoryId next_container = 1;
    ItemId next_item = 1;
    std::unordered_map<ReservationId, Reservation> reservations;
};
}
