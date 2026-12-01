#include "gamekit/economy/economy_manager.hpp"
#include "gamekit/economy/template_loader.hpp"
#include <iostream>
using namespace gamekit::economy;
int main(int argc,char** argv){
    if(argc!=2)return 1;
    auto d=load_template(argv[1]);if(!d)return 1;
    EconomyManager m;gamekit::inventory::InventoryManager i;
    if(m.register_currency("gold")||m.register_market(d.value))return 1;
    auto p=m.create_wallet("gold").value,s=m.create_wallet("gold").value;
    if(m.deposit(1,p,200)||m.deposit(2,s,500))return 1;
    using E=gamekit::inventory::InventoryError;
    if(i.register_template({1,"iron_sword","Sword","weapon",1,500,{}})!=E::none)return 1;
    auto bag=i.create(10,10000).value,stock=i.create(10,10000).value;
    if(i.add(stock,"iron_sword",10)!=E::none||m.trade(i,3,"market.basic","iron_sword",ECONOMY_BUY,1,p,s,bag,stock))return 1;
    std::cout<<"player="<<m.balance(p).value<<" merchant="<<m.balance(s).value<<" ledger="<<m.ledger_count()<<'\n';
    return m.balance(p).value==100&&m.balance(s).value==600?0:1;
}
