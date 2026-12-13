#pragma once

#include "escrow.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include "gamekit/inventory/inventory_manager.hpp"

namespace gamekit::composition {
// 只有组合层把交付引用解释为容器编号。
inline bool deliver_items(inventory::InventoryManager& bags, const economy::Record& record) {
    return bags.transfer(record.source_ref, record.target_ref, record.item_definition_id,
                         record.quantity) == inventory::InventoryError::none;
}

inline economy::Error trade(economy::EconomyManager& market, inventory::InventoryManager& bags,
                            const economy::TradeRequest& request) {
    return market.settle(request, [&](const auto& r) { return deliver_items(bags, r); });
}
}
