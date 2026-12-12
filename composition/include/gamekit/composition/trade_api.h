#pragma once
#include "gamekit/economy/economy_api.h"
#include "gamekit/inventory/inventory_api.h"
#ifdef __cplusplus
extern "C" {
#endif
economy_error economy_buy(economy_context*,inventory_context*,uint64_t request,const char* market,const char* item,uint32_t quantity,
                          uint64_t player_wallet,uint64_t merchant_wallet,uint64_t player_inventory,uint64_t merchant_inventory);
economy_error economy_sell(economy_context*,inventory_context*,uint64_t request,const char* market,const char* item,uint32_t quantity,
                           uint64_t player_wallet,uint64_t merchant_wallet,uint64_t player_inventory,uint64_t merchant_inventory);
#ifdef __cplusplus
}
#endif
