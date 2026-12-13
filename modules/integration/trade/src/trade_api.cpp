#include "gamekit/composition/trade_api.h"
#include "gamekit/composition/trade.hpp"
namespace {
int32_t deliver(void* user,const economy_record* record){
    auto* bags=gamekit::inventory::context_manager(static_cast<inventory_context*>(user));
    return gamekit::composition::deliver_items(*bags,*record);
}
economy_error trade(economy_context* c,inventory_context* i,uint64_t request,const char* market,const char* item,
    uint32_t quantity,uint64_t player,uint64_t merchant,uint64_t bag,uint64_t stock,uint32_t operation){
    if(!i)return ECONOMY_INVALID_ARGUMENT;
    return economy_settle(c,request,market,item,operation,quantity,player,merchant,bag,stock,deliver,i);
}
}
extern "C" {
economy_error economy_buy(economy_context* c,inventory_context* i,uint64_t req,const char* m,const char* item,uint32_t n,uint64_t p,uint64_t s,uint64_t b,uint64_t stock){return trade(c,i,req,m,item,n,p,s,b,stock,ECONOMY_BUY);}
economy_error economy_sell(economy_context* c,inventory_context* i,uint64_t req,const char* m,const char* item,uint32_t n,uint64_t p,uint64_t s,uint64_t b,uint64_t stock){return trade(c,i,req,m,item,n,p,s,b,stock,ECONOMY_SELL);}
}
