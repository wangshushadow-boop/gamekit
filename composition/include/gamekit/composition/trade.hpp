#pragma once
#include "gamekit/economy/economy_manager.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
namespace gamekit::composition {
inline bool deliver_items(inventory::InventoryManager& bags,const economy::Record& record){
    return bags.transfer_quantity(record.source_ref,record.target_ref,record.item_definition_id,
        record.quantity,[]{return true;})==inventory::InventoryError::none;
}
inline economy::Error trade(economy::EconomyManager& market,inventory::InventoryManager& bags,
    uint64_t request,std::string_view shop,std::string_view item,uint32_t operation,uint32_t quantity,
    uint64_t player,uint64_t merchant,uint64_t bag,uint64_t stock){
    return market.settle(request,shop,item,operation,quantity,player,merchant,bag,stock,
        [&](const auto& r){return deliver_items(bags,r);});
}
}
