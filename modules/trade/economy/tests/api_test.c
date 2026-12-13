#include "gamekit/economy/economy_api.h"
#ifdef GAMEKIT_ECONOMY_YAML
#include "gamekit/economy/economy_yaml_api.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static int32_t deliver(void* count,const economy_record* r){
    ++*(int*)count;
    return r->quantity>0;
}
int main(int argc,char** argv){
    economy_context* e=economy_create_context();int count=0;CHECK(e);
    CHECK(economy_register_currency(e,"gold")==0);
#ifdef GAMEKIT_ECONOMY_YAML
    CHECK(argc==2&&economy_load_template(e,argv[1])==0);
#else
    (void)argc;
    (void)argv;
    const economy_quote_entry bread={"bread",5,3};
    CHECK(economy_register_market(e,"market.basic","gold",&bread,1)==0);
#endif
    economy_price price={0};
    CHECK(!economy_calculate_price(101,7500,2,&price)&&price.total_price_minor==150);
    CHECK(economy_calculate_price(UINT64_MAX,10000,2,&price)==ECONOMY_OVERFLOW&&price.total_price_minor==150);
    uint64_t p,s,balance;CHECK(economy_create_wallet(e,"gold",&p)==0&&economy_create_wallet(e,"gold",&s)==0);
    CHECK(economy_deposit(e,1,p,100)==0&&economy_deposit(e,2,s,100)==0);
    CHECK(economy_settle(e,3,"market.basic","bread",ECONOMY_BUY,2,p,s,1,2,deliver,&count)==0);
    CHECK(economy_settle(e,3,"market.basic","bread",ECONOMY_BUY,2,p,s,1,2,deliver,&count)==0);
    CHECK(economy_get_balance(e,p,&balance)==0&&balance==90);
    CHECK(economy_settle(e,4,"market.basic","bread",ECONOMY_SELL,1,p,s,1,2,deliver,&count)==0);
    CHECK(economy_get_balance(e,p,&balance)==0&&balance==93&&count==2);
    economy_record rows[4];uint32_t written;
    CHECK(economy_get_record_stride()==248&&economy_get_ledger_count(e)==4);
    CHECK(economy_get_ledger(e,0,rows,4,&written)==0&&written==4&&rows[2].quantity==2);
    economy_destroy_context(e);puts("Economy C ABI passed");
}
