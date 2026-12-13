#ifndef GAMEKIT_ECONOMY_TYPES_H
#define GAMEKIT_ECONOMY_TYPES_H

#include <stdint.h>

/* C 和 C++ 共用的错误码、操作类型及只读结果布局。 */
typedef int32_t economy_error;
enum { ECONOMY_OK=0, ECONOMY_INVALID_ARGUMENT=1, ECONOMY_UNKNOWN_CURRENCY=2, ECONOMY_DUPLICATE=3,
       ECONOMY_INVALID_WALLET=4, ECONOMY_INSUFFICIENT_FUNDS=5, ECONOMY_OVERFLOW=6, ECONOMY_NOT_EMPTY=7,
       ECONOMY_UNKNOWN_MARKET=8, ECONOMY_UNKNOWN_PRODUCT=9, ECONOMY_DELIVERY_REJECTED=10,
       ECONOMY_REQUEST_CONFLICT=11, ECONOMY_PARSE_ERROR=12, ECONOMY_IO_ERROR=13, ECONOMY_INTERNAL_ERROR=14,
       ECONOMY_INVALID_FREEZE=15 };
enum { ECONOMY_DEPOSIT=1, ECONOMY_WITHDRAW=2, ECONOMY_TRANSFER=3, ECONOMY_BUY=4, ECONOMY_SELL=5,
       ECONOMY_FREEZE=6, ECONOMY_TRANSFER_FROZEN=7, ECONOMY_RELEASE=8 };
typedef struct economy_price { uint64_t unit_price_minor,total_price_minor; } economy_price;
typedef struct economy_record {
    /* 冻结、划拨和解冻的 source_ref 指向首次冻结的 request_id，target_ref 是请求上下文字节数。 */
    uint64_t request_id,from_wallet,to_wallet,amount_minor,source_ref,target_ref;
    uint32_t operation,quantity;
    char item_definition_id[64],market_id[64],currency_id[64];
} economy_record;

#endif
