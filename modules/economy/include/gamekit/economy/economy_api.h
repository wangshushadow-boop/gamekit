#ifndef GAMEKIT_ECONOMY_API_H
#define GAMEKIT_ECONOMY_API_H
#include <stdint.h>
#include "gamekit/inventory/inventory_api.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct economy_context economy_context;
typedef int32_t economy_error;
enum { ECONOMY_OK=0, ECONOMY_INVALID_ARGUMENT=1, ECONOMY_UNKNOWN_CURRENCY=2, ECONOMY_DUPLICATE=3,
       ECONOMY_INVALID_WALLET=4, ECONOMY_INSUFFICIENT_FUNDS=5, ECONOMY_OVERFLOW=6, ECONOMY_NOT_EMPTY=7,
       ECONOMY_UNKNOWN_MARKET=8, ECONOMY_UNKNOWN_PRODUCT=9, ECONOMY_INVENTORY_REJECTED=10,
       ECONOMY_REQUEST_CONFLICT=11, ECONOMY_PARSE_ERROR=12, ECONOMY_IO_ERROR=13, ECONOMY_INTERNAL_ERROR=14 };
enum { ECONOMY_DEPOSIT=1, ECONOMY_WITHDRAW=2, ECONOMY_TRANSFER=3, ECONOMY_BUY=4, ECONOMY_SELL=5 };
typedef struct economy_price { uint64_t unit_price_minor,total_price_minor; } economy_price;
typedef struct economy_record {
    uint64_t request_id,from_wallet,to_wallet,amount_minor,source_inventory,target_inventory;
    uint32_t operation,quantity;
    char item_definition_id[64],market_id[64],currency_id[64];
} economy_record;
economy_context* economy_create_context(void);
void economy_destroy_context(economy_context* context);
economy_error economy_register_currency(economy_context*,const char* id);
economy_error economy_load_template(economy_context*,const char* path);
economy_error economy_create_wallet(economy_context*,const char* currency_id,uint64_t* out);
economy_error economy_destroy_wallet(economy_context*,uint64_t wallet);
economy_error economy_get_balance(const economy_context*,uint64_t wallet,uint64_t* out);
economy_error economy_deposit(economy_context*,uint64_t request,uint64_t wallet,uint64_t amount);
economy_error economy_withdraw(economy_context*,uint64_t request,uint64_t wallet,uint64_t amount);
economy_error economy_transfer(economy_context*,uint64_t request,uint64_t from,uint64_t to,uint64_t amount);
/* 10000 基点为原价，先按基点向下取整单价，再乘数量。 */
economy_error economy_calculate_price(uint64_t base_unit_price_minor,uint32_t multiplier_bps,uint32_t quantity,economy_price* out);
economy_error economy_quote(const economy_context*,const char* market,const char* item,uint32_t operation,uint32_t quantity,economy_price* out);
/* 买卖参数始终以玩家、商人顺序传入。Inventory Context 必须在 Economy 使用期间保持存活；每个 Economy 仅绑定一个 Inventory。 */
economy_error economy_buy(economy_context*,inventory_context*,uint64_t request,const char* market,const char* item,uint32_t quantity,
                          uint64_t player_wallet,uint64_t merchant_wallet,uint64_t player_inventory,uint64_t merchant_inventory);
economy_error economy_sell(economy_context*,inventory_context*,uint64_t request,const char* market,const char* item,uint32_t quantity,
                           uint64_t player_wallet,uint64_t merchant_wallet,uint64_t player_inventory,uint64_t merchant_inventory);
uint64_t economy_get_ledger_count(const economy_context*);
uint32_t economy_get_record_stride(void);
economy_error economy_get_ledger(const economy_context*,uint64_t offset,economy_record* out,uint32_t capacity,uint32_t* written);
#ifdef __cplusplus
}
#endif
#endif
