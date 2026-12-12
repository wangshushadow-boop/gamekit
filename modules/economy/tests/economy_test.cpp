#include "gamekit/economy/economy_manager.hpp"
#include "gamekit/economy/template_loader.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <array>
using namespace gamekit::economy;

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    CHECK(argc==2);
    EconomyManager m;
    CHECK(m.register_currency("gold")==0&&m.register_currency("silver")==0);
    CHECK(m.register_currency("gold")==ECONOMY_DUPLICATE);
    auto market=load_template(argv[1]);CHECK(market&&m.register_market(market.value)==0);
    const auto p=m.create_wallet("gold").value,s=m.create_wallet("gold").value,foreign=m.create_wallet("silver").value;
    CHECK(m.deposit(1,p,100)==0&&m.deposit(2,s,500)==0);
    CHECK(m.deposit(1,p,100)==0&&m.balance(p).value==100);
    CHECK(m.deposit(1,p,101)==ECONOMY_REQUEST_CONFLICT);
    CHECK(m.transfer(3,p,foreign,1)==ECONOMY_UNKNOWN_CURRENCY);
    CHECK(m.withdraw(3,p,101)==ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(m.destroy_wallet(p)==ECONOMY_NOT_EMPTY);
    Price price{};CHECK(calculate_price(101,7500,2,price)==0&&price.unit_price_minor==75&&price.total_price_minor==150);
    CHECK(calculate_price(UINT64_MAX,10000,1,price)==0&&price.total_price_minor==UINT64_MAX);
    CHECK(calculate_price(UINT64_MAX,10001,1,price)==ECONOMY_OVERFLOW);
    CHECK(calculate_price(UINT64_MAX,10000,2,price)==ECONOMY_OVERFLOW);
    CHECK(m.deposit(3,foreign,UINT64_MAX)==0&&m.deposit(4,foreign,1)==ECONOMY_OVERFLOW);
    CHECK(m.withdraw(4,foreign,UINT64_MAX)==0&&m.destroy_wallet(foreign)==0);
    CHECK(m.withdraw(4,foreign,UINT64_MAX)==0);
    int deliveries=0;
    auto settle=[&](EconomyManager& e,uint32_t n,bool accept){
        return e.settle(5,"market.basic","bread",ECONOMY_BUY,n,p,s,1,2,[&](const Record& r){
            if(!accept||r.source_ref!=2||r.target_ref!=1)return false;
            ++deliveries;return true;
        });
    };
    CHECK(settle(m,3,false)==ECONOMY_DELIVERY_REJECTED&&m.ledger_count()==4&&m.balance(p).value==100);
    try{
        m.settle(5,"market.basic","bread",ECONOMY_BUY,3,p,s,1,2,[](const Record&)->bool{throw 42;});
        return 1;
    }catch(int){}
    CHECK(settle(m,3,true)==0&&deliveries==1&&m.balance(p).value==85);
    auto next=market.value;
    for(auto& q:next.quotes)q.buy_price_minor+=7;
    CHECK(m.replace_market(next)==0);
    CHECK(settle(m,3,true)==0&&deliveries==1);
    CHECK(settle(m,4,true)==ECONOMY_REQUEST_CONFLICT);
    EconomyManager restored;
    CHECK(!restored.register_currency("gold")&&!restored.register_currency("silver")&&!restored.register_market(next));
    auto saved=m.capture(),bad=saved;
    bad.wallets.at(p).balance++;
    Error restore_error{};
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    bad=saved;bad.ledger.push_back(bad.ledger.back());
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    bad=saved;bad.ledger[0].currency_id[63]='x';
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    CHECK(restored.restore(saved,&restore_error)&&restore_error==ECONOMY_OK&&restored.balance(p).value==85);
    CHECK(settle(restored,3,true)==0&&deliveries==1);
    CHECK(restored.withdraw(4,foreign,UINT64_MAX)==0&&restored.create_wallet("gold").value==saved.next_wallet);
}
