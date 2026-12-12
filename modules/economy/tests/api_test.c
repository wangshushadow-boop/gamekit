#include "gamekit/economy/economy_api.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static int32_t deliver(void* count,const economy_record* r){
    ++*(int*)count;
    return r->quantity>0;
}
int main(int argc,char** argv){
    CHECK(argc==2);
    economy_context* e=economy_create_context();int count=0;CHECK(e);
    CHECK(economy_register_currency(e,"gold")==0&&economy_load_template(e,argv[1])==0);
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
