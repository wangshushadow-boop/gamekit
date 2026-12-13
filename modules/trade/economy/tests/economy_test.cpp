#include "gamekit/economy/economy.hpp"
#include <cstdlib>
#include <iostream>
using namespace gamekit::economy;

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(){
    EconomyManager m;
    CHECK(m.register_currency("gold")==0&&m.register_currency("silver")==0);
    CHECK(m.register_currency("gold")==ECONOMY_DUPLICATE);
    const MarketDefinition market{1,"market.basic","gold",{{"bread",5,3}}};
    CHECK(m.register_market(market)==0);
    const auto p=m.create_wallet("gold").value,s=m.create_wallet("gold").value,foreign=m.create_wallet("silver").value;
    CHECK(m.deposit(1,p,100)==0&&m.deposit(2,s,500)==0);
    CHECK(m.deposit(1,p,100)==0&&m.balance(p).value==100);
    CHECK(m.deposit(1,p,101)==ECONOMY_REQUEST_CONFLICT);
    CHECK(m.transfer(3,p,foreign,1)==ECONOMY_UNKNOWN_CURRENCY);
    CHECK(m.withdraw(3,p,101)==ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(m.destroy_wallet(p)==ECONOMY_NOT_EMPTY);
    const auto price=calculate_price(101,7500,2);
    CHECK(price&&price.value.unit_price_minor==75&&price.value.total_price_minor==150);
    CHECK(calculate_price(UINT64_MAX,10000,1).value.total_price_minor==UINT64_MAX);
    CHECK(calculate_price(UINT64_MAX,10001,1).error==ECONOMY_OVERFLOW);
    CHECK(calculate_price(UINT64_MAX,10000,2).error==ECONOMY_OVERFLOW);
    CHECK(m.deposit(3,foreign,UINT64_MAX)==0&&m.deposit(4,foreign,1)==ECONOMY_OVERFLOW);
    CHECK(m.withdraw(4,foreign,UINT64_MAX)==0&&m.destroy_wallet(foreign)==0);
    CHECK(m.withdraw(4,foreign,UINT64_MAX)==0);
    int deliveries=0;
    auto settle=[&](EconomyManager& e,uint32_t n,bool accept){
        return e.settle({5,"market.basic","bread",ECONOMY_BUY,n,{p,1},{s,2}},[&](const Record& r){
            if(!accept||r.source_ref!=2||r.target_ref!=1)return false;
            ++deliveries;return true;
        });
    };
    CHECK(settle(m,3,false)==ECONOMY_DELIVERY_REJECTED&&m.ledger().size()==4&&m.balance(p).value==100);
    try{
        m.settle({5,"market.basic","bread",ECONOMY_BUY,3,{p,1},{s,2}},[](const Record&)->bool{throw 42;});
        return 1;
    }catch(int){}
    CHECK(m.settle({5,"market.basic","bread",ECONOMY_BUY,3,{p,1},{s,2}},[&](const Record&){
        CHECK(m.deposit(6,p,1)==ECONOMY_INVALID_ARGUMENT);
        CHECK(m.apply_config(market)==ECONOMY_INVALID_ARGUMENT);
        CHECK(m.balance(p).value==100&&m.ledger().size()==4);
        return false;
    })==ECONOMY_DELIVERY_REJECTED);
    CHECK(settle(m,3,true)==0&&deliveries==1&&m.balance(p).value==85);
    auto current=m.config(market.id);
    CHECK(current&&current.value.quotes.size()==1);
    auto& next=current.value;
    next.quotes.front().buy_price_minor=12;
    CHECK(m.validate_config(next)==ECONOMY_OK);
    CHECK(m.quote(market.id,"bread",ECONOMY_BUY,1).value.unit_price_minor==5);
    CHECK(m.apply_config(next)==ECONOMY_OK);
    CHECK(m.quote(market.id,"bread",ECONOMY_BUY,1).value.unit_price_minor==12);
    auto invalid=market;
    invalid.quotes.push_back({"bread",3,1});
    CHECK(m.validate_config(invalid)==ECONOMY_INVALID_ARGUMENT);
    CHECK(m.apply_config(invalid)==ECONOMY_INVALID_ARGUMENT);
    CHECK(m.apply_config({1,market.id,"silver",{{"bread",3,1}}})==ECONOMY_UNKNOWN_CURRENCY);
    CHECK(m.apply_config({1,"other","gold",{{"bread",3,1}}})==ECONOMY_UNKNOWN_MARKET);
    CHECK(m.config("other").error==ECONOMY_UNKNOWN_MARKET);
    CHECK(m.quote(market.id,"bread",ECONOMY_BUY,1).value.unit_price_minor==12);
    CHECK(m.balance(p).value==85&&m.balance(s).value==515&&m.ledger().size()==5);
    CHECK(settle(m,3,true)==0&&deliveries==1);
    CHECK(settle(m,4,true)==ECONOMY_REQUEST_CONFLICT);
    EconomyManager restored;
    CHECK(!restored.register_currency("gold")&&!restored.register_currency("silver")&&!restored.register_market(next));
    auto saved=m.capture(),bad=saved;
    bad.wallets.at(p).balance_minor++;
    Error restore_error{};
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    bad=saved;bad.ledger.push_back(bad.ledger.back());
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    bad=saved;bad.ledger[0].currency_id[63]='x';
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    bad=saved;bad.ledger.back().quantity=2;
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    // 已注销的钱包必须归零。拒绝后重建索引时不能留有上一次请求。
    bad=saved;bad.ledger.erase(bad.ledger.begin()+3);
    CHECK(!restored.restore(bad,&restore_error)&&restore_error==ECONOMY_INVALID_ARGUMENT);
    CHECK(restored.ledger().size()==0&&!restored.balance(p));
    CHECK(restored.restore(saved,&restore_error)&&restore_error==ECONOMY_OK&&restored.balance(p).value==85);
    CHECK(settle(restored,3,true)==0&&deliveries==1);
    CHECK(restored.withdraw(4,foreign,UINT64_MAX)==0&&restored.create_wallet("gold").value==saved.next_wallet);
}
