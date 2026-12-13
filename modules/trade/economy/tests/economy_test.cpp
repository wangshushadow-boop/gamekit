#include "gamekit/economy/economy.hpp"
#include <cstdlib>
#include <iostream>
using namespace gamekit::economy;

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

static void frozen_payments() {
    EconomyManager m;
    const MarketDefinition market{1,"market","gold",{{"bread",5,3}}};
    auto setup = [&](EconomyManager& manager) {
        CHECK(!manager.register_currency("gold") && !manager.register_currency("silver"));
        CHECK(!manager.register_market(market));
    };
    setup(m);
    const auto p = m.create_wallet("gold").value, s = m.create_wallet("gold").value;
    const auto foreign = m.create_wallet("silver").value;
    CHECK(m.same_currency(p,s) && m.same_currency(p,p) && !m.same_currency(p,foreign));
    CHECK(!m.same_currency(0,p) && !m.same_currency(p,99) && !m.same_currency(99,99));
    CHECK(!m.available(0) && !m.frozen(99) && !m.remaining(0));
    CHECK(!m.deposit(1,p,100) && !m.deposit(2,s,UINT64_MAX));
    CHECK(m.freeze(3,p,0) == ECONOMY_INVALID_ARGUMENT);
    CHECK(m.freeze(3,p,101) == ECONOMY_INSUFFICIENT_FUNDS);
    int calls = 0;
    auto accept = [&](const Record&) { ++calls; return true; };
    CHECK(m.freeze(3,p,70,[&](const Record& r) {
        CHECK(m.same_currency(p,s) && !m.same_currency(p,foreign));
        CHECK(!m.remaining(3) && !m.freeze_context(3) && !m.frozen(p).value && m.capture().request_contexts.empty());
        CHECK(m.freeze(4,p,10) == ECONOMY_INVALID_ARGUMENT);
        CHECK(r.source_ref == 3 && r.amount_minor == 70);
        return false;
    },"stock") == ECONOMY_DELIVERY_REJECTED);
    CHECK(!m.freeze(3,p,70,accept,"stock") && !m.freeze(3,p,70,accept,"stock") && calls == 1);
    CHECK(m.freeze(3,p,70,accept,"other") == ECONOMY_REQUEST_CONFLICT);
    CHECK(!m.freeze(4,p,28));
    CHECK(m.balance(p).value == 100 && m.frozen(p).value == 98 && m.available(p).value == 2);
    CHECK(m.withdraw(5,p,3) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(m.transfer(5,p,s,3) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(m.settle({5,"market","bread",ECONOMY_BUY,1,{p,1},{s,2}},accept) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(m.settle({5,"market","bread",ECONOMY_SELL,1,{s,2},{p,1}},accept) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(m.transfer_frozen(5,3,p,s,71) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(m.transfer_frozen(5,3,p,s,1) == ECONOMY_OVERFLOW);
    CHECK(m.transfer_frozen(5,3,p,foreign,1) == ECONOMY_UNKNOWN_CURRENCY);
    CHECK(m.transfer_frozen(5,3,s,p,1) == ECONOMY_INVALID_FREEZE);
    CHECK(m.release(5,1,p) == ECONOMY_INVALID_FREEZE && m.release(5,3,s) == ECONOMY_INVALID_FREEZE);
    CHECK(!m.withdraw(5,s,UINT64_MAX) && !m.withdraw(6,p,2));
    CHECK(m.destroy_wallet(p) == ECONOMY_NOT_EMPTY);
    try {
        m.transfer_frozen(7,3,p,s,20,[](const Record&)->bool { throw 42; });
        CHECK(false);
    } catch (int) {}
    CHECK(m.remaining(3).value == 70 && m.ledger().size() == 6 && m.balance(s).value == 0);
    CHECK(!m.transfer_frozen(7,3,p,s,20,accept,"batch") && calls == 2);
    CHECK(m.transfer_frozen(7,4,p,s,20,accept,"batch") == ECONOMY_REQUEST_CONFLICT);
    CHECK(m.remaining(3).value == 50 && m.frozen(p).value == 78 && m.available(p).value == 0);

    const auto saved = m.capture();
    EconomyManager restored;
    setup(restored);
    auto bad = saved;
    bad.wallets.at(p).frozen_minor--;
    CHECK(!restored.restore(bad));
    bad = saved;
    bad.ledger.back().source_ref = 2;
    CHECK(!restored.restore(bad));
    bad = saved;
    bad.request_contexts.erase(3);
    CHECK(!restored.restore(bad));
    bad = saved;
    bad.request_contexts.emplace(999,"orphan");
    CHECK(!restored.restore(bad));
    CHECK(restored.restore(saved) && restored.remaining(3).value == 50);
    CHECK(restored.freeze_context(3).value == "stock" && restored.freeze_context(7).error == ECONOMY_INVALID_FREEZE);
    CHECK(!restored.transfer_frozen(7,3,p,s,20,accept,"batch") && calls == 2);
    CHECK(restored.transfer_frozen(7,3,p,s,20,accept,"other") == ECONOMY_REQUEST_CONFLICT);
    CHECK(!restored.transfer_frozen(8,3,p,s,10,accept) && calls == 3);
    CHECK(restored.release(9,3,p,[&](const Record& r) {
        CHECK(r.amount_minor == 40 && restored.remaining(3).value == 40);
        return false;
    }) == ECONOMY_DELIVERY_REJECTED);
    CHECK(!restored.release(9,3,p,accept) && !restored.release(9,3,p,accept) && calls == 4);
    CHECK(restored.release(10,3,p,accept) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(restored.transfer_frozen(10,3,p,s,1,accept) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(!restored.transfer_frozen(10,4,p,s,28,accept) && calls == 5);
    CHECK(!restored.remaining(4).value && !restored.frozen(p).value && restored.available(p).value == 40);
    CHECK(restored.balance(s).value == 58 && restored.balance(p).value == 40);
    CHECK(!restored.withdraw(11,p,40) && !restored.destroy_wallet(p));
    CHECK(!restored.same_currency(s,p));
    EconomyManager closed;
    setup(closed);
    bad = restored.capture();
    bad.ledger[8].amount_minor--;
    CHECK(!closed.restore(bad));
    CHECK(closed.restore(restored.capture()) && !closed.release(9,3,p,accept) && calls == 5);
    CHECK(closed.freeze_context(3).value == "stock" && closed.freeze_context(4).value.empty());
}

int main(){
    frozen_payments();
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
