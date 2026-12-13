#include "gamekit/composition/trade_api.h"
#include "gamekit/inventory/inventory_yaml_api.h"
#include "gamekit/economy/economy_yaml_api.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
    CHECK(argc==3);
    economy_context* e=economy_create_context();inventory_context* i=inventory_create_context();CHECK(e&&i);
    CHECK(economy_register_currency(e,"gold")==0&&economy_load_template(e,argv[1])==0);
    CHECK(inventory_load_template(i,argv[2])==0);
    uint64_t p,s,b,stock,balance;CHECK(economy_create_wallet(e,"gold",&p)==0&&economy_create_wallet(e,"gold",&s)==0);
    CHECK(economy_deposit(e,1,p,100)==0&&economy_deposit(e,2,s,100)==0);
    CHECK(inventory_create(i,2,10000,&b)==0&&inventory_create(i,2,10000,&stock)==0);
    CHECK(inventory_add(i,stock,"bread",10)==0);
    CHECK(economy_buy(e,i,3,"market.basic","bread",2,p,s,b,stock)==0);
    CHECK(economy_buy(e,i,3,"market.basic","bread",2,p,s,b,stock)==0);
    CHECK(economy_get_balance(e,p,&balance)==0&&balance==90);
    CHECK(economy_sell(e,i,4,"market.basic","bread",1,p,s,b,stock)==0);
    CHECK(economy_get_balance(e,p,&balance)==0&&balance==93);
    economy_record rows[4];uint32_t written;
    CHECK(economy_get_record_stride()==248&&economy_get_ledger_count(e)==4);
    CHECK(economy_get_ledger(e,0,rows,4,&written)==0&&written==4&&rows[2].quantity==2);
    economy_destroy_context(e);inventory_destroy_context(i);puts("Economy C ABI passed");
}
