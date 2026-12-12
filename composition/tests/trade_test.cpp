#include "gamekit/composition/trade.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include "gamekit/economy/template_loader.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <array>
using namespace gamekit::economy;
namespace inv=gamekit::inventory;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    CHECK(argc==2);
    EconomyManager m;inv::InventoryManager inventory;
    CHECK(m.register_currency("gold")==0&&m.register_currency("silver")==0);
    CHECK(m.register_currency("gold")==ECONOMY_DUPLICATE);
    auto market=load_template(argv[1]);CHECK(market&&m.register_market(market.value)==0);
    const auto p=m.create_wallet("gold").value,s=m.create_wallet("gold").value;
    CHECK(m.deposit(1,p,100)==0&&m.deposit(2,s,500)==0);
    inv::ItemDefinition bread{1,"bread","Bread","food",10,10};
    CHECK(inventory.register_template(bread)==inv::InventoryError::none);
    const auto bag=inventory.create(1,100).value,stock=inventory.create(10,1000).value;
    CHECK(inventory.add(bag,"bread",2)==inv::InventoryError::none);
    CHECK(inventory.add(stock,"bread",25)==inv::InventoryError::none);
    const auto trade=[&](uint64_t req,uint32_t op,uint32_t n){return gamekit::composition::trade(m,inventory,req,"market.basic","bread",op,n,p,s,bag,stock);};
    CHECK(trade(5,ECONOMY_BUY,3)==0&&m.balance(p).value==85&&m.balance(s).value==515);
    CHECK(inventory.get_snapshot(bag).value.items[0].quantity==5);
    CHECK(trade(5,ECONOMY_BUY,3)==0&&inventory.get_snapshot(bag).value.items[0].quantity==5);
    CHECK(trade(5,ECONOMY_BUY,4)==ECONOMY_REQUEST_CONFLICT);
    CHECK(trade(6,ECONOMY_BUY,6)==ECONOMY_DELIVERY_REJECTED&&m.balance(p).value==85);
    CHECK(trade(6,ECONOMY_SELL,5)==0&&m.balance(p).value==100&&m.balance(s).value==500);
    CHECK(inventory.get_snapshot(bag).value.items.empty());
    CHECK(trade(7,ECONOMY_SELL,1)==ECONOMY_DELIVERY_REJECTED);
    CHECK(trade(7,ECONOMY_BUY,10)==0&&m.balance(p).value==50);
    auto snapshot=inventory.get_snapshot(stock).value;uint32_t count=0;for(auto& i:snapshot.items)count+=i.quantity;
    CHECK(count==17&&m.balance(p).value+m.balance(s).value==600);
    const auto before=inventory.get_snapshot(bag).value;
    CHECK(inventory.transfer_quantity(bag,stock,"bread",2,[]{return false;})==inv::InventoryError::invalid_argument);
    CHECK(inventory.get_snapshot(bag).value.items[0].quantity==before.items[0].quantity);
    CHECK(m.ledger_count()==5);
    std::array<Record,4> ledger{};uint32_t written=0;
    CHECK(m.get_ledger(2,ledger,written)==0&&written==3&&ledger[0].request_id==5&&ledger[2].amount_minor==50);
    CHECK(m.get_ledger(999,ledger,written)==ECONOMY_INVALID_ARGUMENT);
    std::cout<<"Economy transaction invariants passed\n";
}
