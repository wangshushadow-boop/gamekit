#include "gamekit/economy/economy_manager.hpp"
#include "gamekit/economy/template_loader.hpp"
#include <utility>
using namespace gamekit::economy;
struct economy_context{EconomyManager manager;};
static_assert(sizeof(economy_record)==248&&sizeof(economy_price)==16);
namespace {template<class F> economy_error guard(F&& f){try{return f();}catch(...){return ECONOMY_INTERNAL_ERROR;}}
}
extern "C" {
economy_context* economy_create_context(void){try{return new economy_context;}catch(...){return nullptr;}}
void economy_destroy_context(economy_context* c){delete c;}
economy_error economy_register_currency(economy_context* c,const char* id){if(!c||!id)return ECONOMY_INVALID_ARGUMENT;return guard([&]{return c->manager.register_currency(id);});}
economy_error economy_load_template(economy_context* c,const char* path){if(!c||!path)return ECONOMY_INVALID_ARGUMENT;return guard([&]{auto r=load_template(std::filesystem::u8path(path));return r?c->manager.register_market(std::move(r.value)):r.error;});}
economy_error economy_create_wallet(economy_context* c,const char* currency,uint64_t* out){if(!c||!currency||!out)return ECONOMY_INVALID_ARGUMENT;return guard([&]{auto r=c->manager.create_wallet(currency);if(r)*out=r.value;return r.error;});}
economy_error economy_destroy_wallet(economy_context* c,uint64_t w){return c?guard([&]{return c->manager.destroy_wallet(w);}):ECONOMY_INVALID_ARGUMENT;}
economy_error economy_get_balance(const economy_context* c,uint64_t w,uint64_t* out){if(!c||!out)return ECONOMY_INVALID_ARGUMENT;return guard([&]{auto r=c->manager.balance(w);if(r)*out=r.value;return r.error;});}
economy_error economy_deposit(economy_context* c,uint64_t request,uint64_t w,uint64_t amount){return c?guard([&]{return c->manager.deposit(request,w,amount);}):ECONOMY_INVALID_ARGUMENT;}
economy_error economy_withdraw(economy_context* c,uint64_t request,uint64_t w,uint64_t amount){return c?guard([&]{return c->manager.withdraw(request,w,amount);}):ECONOMY_INVALID_ARGUMENT;}
economy_error economy_transfer(economy_context* c,uint64_t request,uint64_t from,uint64_t to,uint64_t amount){return c?guard([&]{return c->manager.transfer(request,from,to,amount);}):ECONOMY_INVALID_ARGUMENT;}
economy_error economy_calculate_price(uint64_t base,uint32_t bps,uint32_t n,economy_price* out){return out?calculate_price(base,bps,n,*out):ECONOMY_INVALID_ARGUMENT;}
economy_error economy_quote(const economy_context* c,const char* m,const char* item,uint32_t op,uint32_t n,economy_price* out){if(!c||!m||!item||!out)return ECONOMY_INVALID_ARGUMENT;return guard([&]{auto r=c->manager.quote(m,item,op,n);if(r)*out=r.value;return r.error;});}
economy_error economy_settle(economy_context* c,uint64_t request,const char* market,const char* item,
    uint32_t operation,uint32_t quantity,uint64_t player,uint64_t merchant,
    uint64_t player_ref,uint64_t merchant_ref,economy_delivery deliver,void* user){
    if(!c||!market||!item||!deliver)return ECONOMY_INVALID_ARGUMENT;
    return guard([&]{return c->manager.settle(request,market,item,operation,quantity,player,merchant,
        player_ref,merchant_ref,[&](const Record& record){return deliver(user,&record)!=0;});});
}
uint64_t economy_get_ledger_count(const economy_context* c){return c?c->manager.ledger_count():0;}
uint32_t economy_get_record_stride(void){return sizeof(economy_record);}
economy_error economy_get_ledger(const economy_context* c,uint64_t offset,economy_record* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(capacity&&!out))return ECONOMY_INVALID_ARGUMENT;
    return c->manager.get_ledger(offset,capacity?std::span<economy_record>(out,capacity):std::span<economy_record>{},*written);
}
}
