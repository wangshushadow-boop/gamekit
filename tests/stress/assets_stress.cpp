#include "gamekit/composition/loadouts.hpp"
#include "gamekit/composition/trade.hpp"
#include <iostream>
#include <vector>
using namespace gamekit;
using IE=inventory::InventoryError;
using CE=character::CharacterError;
using EE=composition::EquipmentError;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<" "<<#x<<'\n';return 1;}}while(false)

// 每个角色仅有一个格子。满包购买、重复请求、卸下失败都必须保持跨模块不变量。
int main(int argc,char** argv){
    const unsigned count=argc>1?std::stoul(argv[1]):10000;
    const unsigned rounds=argc>2?std::stoul(argv[2]):10;
    CHECK(count&&rounds);
    character::CharacterManager actors;
    character::CharacterDefinition worker;
    worker.id="worker";worker.name="工人";worker.attributes={{"yield",2}};worker.growth={{"yield",1}};
    CHECK(actors.register_template(worker)==CE::none);
    inventory::InventoryManager bags;
    CHECK(bags.register_template({1,"glove","手套","tool",1,50})==IE::none);
    CHECK(bags.register_template({1,"ore","矿石","material",count,10})==IE::none);
    composition::Loadouts gear(actors,bags);
    constexpr uint32_t hand=0;
    CHECK(gear.apply_config(equipment::Layout{{"main_hand",{"tool"}}})==EE::none);
    CHECK(gear.register_template({1,"work","glove","main_hand",{{"yield",equipment::ModifierOperation::add,3}}})==EE::none);
    economy::EconomyManager market;
    CHECK(!market.register_currency("token"));
    CHECK(!market.register_market({1,"depot","token",{{"ore",2,2}}}));
    const auto shop=market.create_wallet("token").value;
    const auto stock=bags.create(1,uint64_t(count)*10).value;
    CHECK(bags.add(stock,"ore",count)==IE::none);
    uint64_t request=1;
    struct Row{uint64_t actor,bag,item,wallet;};
    std::vector<Row> players;
    for(unsigned i=0;i<count;++i){
        const character::CharacterId actor=i+1;
        CHECK(actors.create(actor,"worker")==CE::none);
        // 手套和矿石合计 60 克，只触发格位限制，避免同时超重。
        auto bag=bags.create(1,60).value;
        auto wallet=market.create_wallet("token").value;
        CHECK(!market.deposit(request++,wallet,2));
        CHECK(gear.attach(actor,bag)==EE::none&&bags.add(bag,"glove",1)==IE::none);
        players.push_back({actor,bag,bags.get_snapshot(bag).value.items.front().id,wallet});
    }
    for(unsigned n=0;n<rounds;++n)for(auto [actor,bag,item,wallet]:players){
        auto trade=[&](uint64_t id,uint32_t op){
            return composition::trade(market,bags,{id,"depot","ore",op,1,{wallet,bag},{shop,stock}});
        };
        CHECK(actors.set_level(actor,n+1)==CE::none);
        CHECK(trade(request,ECONOMY_BUY)==ECONOMY_DELIVERY_REJECTED);
        CHECK(market.balance(wallet).value==2&&gear.equip(actor,hand,item)==EE::none);
        CHECK(trade(request,ECONOMY_BUY)==0&&trade(request++,ECONOMY_BUY)==0);
        CHECK(gear.unequip(actor,hand)==EE::slots_full);
        CHECK(gear.get_loadout(actor).value.slots[hand].item==item);
        const auto contents=bags.get_snapshot(bag).value;
        CHECK(contents.items.size()==1&&contents.items.front().definition_id=="ore"&&contents.items.front().quantity==1);
        CHECK(market.balance(wallet).value==0);
        CHECK(actors.get_snapshot(actor).value.effective_attributes.at("yield")==5+n);
        CHECK(trade(request++,ECONOMY_SELL)==0&&market.balance(wallet).value==2);
        CHECK(gear.unequip(actor,hand)==EE::none&&bags.get_snapshot(bag).value.items.front().id==item);
        CHECK(actors.get_snapshot(actor).value.effective_attributes.at("yield")==2+n);
    }
    CHECK(market.ledger().size()==request-1&&market.balance(shop).value==0);
    CHECK(bags.get_snapshot(stock).value.items.front().quantity==count);
    for(auto row:players)CHECK(gear.detach(row.actor)==EE::none);
    // 用全新管理器恢复三个状态域，重试最后一次交易不能再次执行交付。
    economy::EconomyManager resumed;
    CHECK(!resumed.register_currency("token"));
    CHECK(!resumed.register_market({1,"depot","token",{{"ore",2,2}}}));
    CHECK(resumed.restore(market.capture()));
    inventory::InventoryManager restored;
    CHECK(restored.register_template({1,"glove","手套","tool",1,50})==IE::none);
    CHECK(restored.register_template({1,"ore","矿石","material",count,10})==IE::none);
    CHECK(restored.restore(bags.capture()));
    character::CharacterManager workers;
    CHECK(workers.register_template(worker)==CE::none);
    for(auto row:players){
        CHECK(workers.restore(actors.capture(row.actor).value));
        CHECK(workers.get_snapshot(row.actor).value.level==rounds);
        CHECK(restored.get_snapshot(row.bag).value.items.front().id==row.item);
        CHECK(resumed.balance(row.wallet).value==2);
    }
    const auto& last=players.back();
    CHECK(!composition::trade(resumed,restored,{request-1,"depot","ore",ECONOMY_SELL,1,
                                {last.wallet,last.bag},{shop,stock}}));
    CHECK(resumed.ledger().size()==request-1&&resumed.balance(shop).value==0);
    std::cout<<"actors="<<count<<" rounds="<<rounds<<" ledger="<<market.ledger().size()
             <<" retries="<<uint64_t(count)*rounds<<" rejections="<<2ULL*count*rounds<<'\n';
}
