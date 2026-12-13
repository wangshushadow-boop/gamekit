#ifndef GAMEKIT_ECONOMY_API_H
#define GAMEKIT_ECONOMY_API_H
#include "types.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct economy_context economy_context;
economy_context* economy_create_context(void);
void economy_destroy_context(economy_context* context);
economy_error economy_register_currency(economy_context*,const char* id);
typedef struct economy_quote_entry {
    const char* item_definition_id;
    uint64_t buy_price_minor, sell_price_minor;
} economy_quote_entry;
/* 字符串和报价数组仅在调用期间借用。 */
economy_error economy_register_market(economy_context*, const char* market, const char* currency,
                                      const economy_quote_entry* quotes, uint32_t count);
economy_error economy_create_wallet(economy_context*,const char* currency_id,uint64_t* out);
economy_error economy_destroy_wallet(economy_context*,uint64_t wallet);
economy_error economy_get_balance(const economy_context*,uint64_t wallet,uint64_t* out);
economy_error economy_deposit(economy_context*,uint64_t request,uint64_t wallet,uint64_t amount);
economy_error economy_withdraw(economy_context*,uint64_t request,uint64_t wallet,uint64_t amount);
economy_error economy_transfer(economy_context*,uint64_t request,uint64_t from,uint64_t to,uint64_t amount);
/* 10000 基点为原价，先按基点向下取整单价，再乘数量。 */
economy_error economy_calculate_price(uint64_t base_unit_price_minor,uint32_t multiplier_bps,uint32_t quantity,economy_price* out);
economy_error economy_quote(const economy_context*,const char* market,const char* item,uint32_t operation,uint32_t quantity,economy_price* out);
/* 交付回调返回非零表示成功。不得重入写操作或销毁上下文，失败不得改变外部状态。 */
typedef int32_t (*economy_delivery)(void*,const economy_record*);
economy_error economy_settle(economy_context*,uint64_t request,const char* market,const char* item,
    uint32_t operation,uint32_t quantity,uint64_t player,uint64_t merchant,
    uint64_t player_ref,uint64_t merchant_ref,economy_delivery deliver,void* user);
uint64_t economy_get_ledger_count(const economy_context*);
uint32_t economy_get_record_stride(void);
economy_error economy_get_ledger(const economy_context*,uint64_t offset,economy_record* out,uint32_t capacity,uint32_t* written);
#ifdef __cplusplus
}
#endif
#endif
