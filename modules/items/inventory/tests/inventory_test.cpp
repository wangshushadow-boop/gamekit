#include "gamekit/inventory/inventory.hpp"
#include <cstdlib>
#include <iostream>
#include <random>
#include <thread>
#include <array>
#include <set>
#include <limits>
using namespace gamekit::inventory;
#define CHECK(x) do { if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1);} } while(false)
using E=InventoryError;
int main(){
    InventoryManager m;
    ItemDefinition bread{1,"bread","面包","food",20,200};
    ItemDefinition sword{1,"iron_sword","铁剑","weapon",1,1500};
    // 独立库存并发分配与批量合成只共用序列，不能重用已发放的编号。
    auto sequence=std::make_shared<ItemIdSequence>();
    CHECK(sequence->initialize(1000));
    std::array<std::vector<ItemId>,4> issued;
    {
        std::vector<std::jthread> workers;
        for(auto& result:issued)workers.emplace_back([&sequence,&sword,&result]{
            InventoryManager local(sequence);
            CHECK(local.register_template(sword)==E::none);
            auto bag=local.create(100,200000).value;
            const Credit credit{bag,"iron_sword",1};
            for(unsigned i=0;i<50;++i){
                CHECK(local.add(bag,"iron_sword",1)==E::none);
                CHECK(local.apply_batch({},std::span(&credit,1))==E::none);
            }
            const auto snapshot=local.get_snapshot(bag);
            for(const auto& row:snapshot.value.items)result.push_back(row.id);
        });
    }
    std::set<ItemId> unique;
    for(const auto& result:issued)for(auto id:result)CHECK(id>=1000&&id<1400&&unique.insert(id).second);
    CHECK(unique.size()==400&&sequence->next()==1400&&!sequence->initialize(1));
    auto limit=std::make_shared<ItemIdSequence>();
    CHECK(limit->initialize(ItemIdSequence::limit));
    InventoryManager last(limit);
    CHECK(last.register_template(sword)==E::none);
    const auto end_bag=last.create(2,5000).value;
    CHECK(last.add(end_bag,"iron_sword",2)==E::id_exhausted);
    CHECK(last.add(end_bag,"iron_sword",1)==E::none&&last.contains_item(ItemIdSequence::limit));
    CHECK(last.add_at(end_bag,"iron_sword",1,1)==E::id_exhausted);
    CHECK(m.register_template(bread)==E::none);
    CHECK(m.register_template(sword)==E::none);
    CHECK(m.register_template(bread)==E::duplicate_definition);
    CHECK(!m.create(0,100));
    auto a=m.create(4,10000).value,b=m.create(4,2000).value;
    CHECK(m.add(a,"bread",25)==E::none);
    auto s=m.get_snapshot(a).value;
    CHECK(s.items.size()==2 && s.items[0].quantity==20 && s.items[1].quantity==5 && s.weight_g==5000);
    auto id=s.items[0].id, other=s.items[1].id;
    CHECK(m.add(a,"missing",1)==E::unknown_definition);
    CHECK(m.add(a,"bread",0)==E::invalid_argument);
    CHECK(m.add(a,"iron_sword",3)==E::slots_full);
    CHECK(m.add(a,"bread",100)==E::weight_limit);
    CHECK(m.get_snapshot(a).value.weight_g==5000 && m.get_snapshot(a).value.items.size()==2);
    auto split=m.split(a,id,4); CHECK(split);
    CHECK(m.merge(a,split.value,other)==E::none);
    CHECK(m.get_snapshot(a).value.items[1].quantity==9);
    CHECK(m.transfer(a,b,id,11).error==E::weight_limit);
    CHECK(m.get_snapshot(a).value.items[0].quantity==16 && m.get_snapshot(b).value.items.empty());
    auto part=m.transfer(a,b,id,6); CHECK(part && part.value!=id);
    CHECK(m.transfer(a,b,id,5).error==E::weight_limit);
    CHECK(m.remove(b,part.value,6)==E::none);
    auto whole=m.transfer(a,b,other,9); CHECK(whole && whole.value==other);
    CHECK(m.remove(a,other,1)==E::invalid_item);
    CHECK(m.destroy(b)==E::not_empty);
    CHECK(m.remove(b,other,10)==E::insufficient_quantity);
    CHECK(m.remove(b,other,9)==E::none && m.destroy(b)==E::none);
    CHECK(!m.get_snapshot(b));
    CHECK(m.get_snapshot(a).value.weight_g==2000);
    CHECK(m.add(a,"iron_sword",1)==E::none);
    auto item=m.get_snapshot(a).value.items.back().id;
    CHECK(m.merge(a,id,item)==E::incompatible_items);
    CHECK(m.split(a,item,1).error==E::insufficient_quantity);
    auto c=m.create(1,10000).value;
    CHECK(m.transfer(a,c,item,1).value==item);
    CHECK(m.transfer(a,c,id,1).error==E::slots_full);
    // 固定格号、跨包交换及同种部分合并。
    auto p=m.create(8,10000).value,q=m.create(8,10000).value;
    CHECK(m.add_at(p,"bread",12,6)==E::none);
    CHECK(m.add_at(q,"bread",15,4)==E::none);
    auto bread_id=m.get_snapshot(p).value.items[0].id;
    CHECK(m.move_item(p,bread_id,q,4)==E::none);
    CHECK(m.get_snapshot(p).value.items[0].quantity==7&&m.get_snapshot(q).value.items[0].quantity==20);
    CHECK(m.move_item(p,bread_id,p,2)==E::none&&m.get_snapshot(p).value.items[0].slot_index==2);
    CHECK(m.add_at(q,"iron_sword",1,1)==E::none);
    CHECK(m.move_item(p,bread_id,q,1)==E::none);
    CHECK(m.get_snapshot(p).value.items[0].definition_id=="iron_sword"&&m.get_snapshot(p).value.items[0].slot_index==2);
    CHECK(m.get_snapshot(q).value.items.back().id==bread_id&&m.get_snapshot(q).value.items.back().slot_index==1);
    auto tiny=m.create(1,100).value;
    CHECK(m.move_item(q,bread_id,tiny,0)==E::weight_limit);
    CHECK(m.get_snapshot(q).value.items.back().id==bread_id&&m.get_snapshot(tiny).value.items.empty());
    CHECK(m.move_item(q,bread_id,p,8)==E::slots_full);
    CHECK(m.get_snapshot(q).value.items.back().slot_index==1);
    // 容量缩减不能挤占已有格位；扩容后可直接使用新增容量。
    {
        InventoryManager bags;
        CHECK(bags.register_template(bread)==E::none);
        const auto bag=bags.create(5,500).value;
        const auto reserved=bags.create_reserved(1,500).value;
        CHECK(bags.add_at(bag,"bread",2,3)==E::none);
        const auto original=bags.get_snapshot(bag).value.items.front();
        const auto watermark=bags.next_item_id();
        CHECK(bags.config(InventoryId{0}).error==E::invalid_inventory);
        const auto rejected=[&](InventoryCapacity capacity,E error){
            CHECK(bags.validate_config(capacity)==error);
            CHECK(bags.apply_config(capacity)==error);
        };
        rejected({0,1,500},E::invalid_inventory);
        rejected({reserved,2,600},E::invalid_argument);
        rejected({bag,0,500},E::invalid_argument);
        rejected({bag,3,600},E::slots_full);
        rejected({bag,6,399},E::weight_limit);
        auto capacity=bags.config(bag).value;
        CHECK(capacity.id==bag && capacity.max_slots==5 && capacity.max_weight_g==500);
        CHECK(bags.config(reserved).value.max_slots==1);
        capacity.max_slots=4;
        capacity.max_weight_g=400;
        CHECK(bags.validate_config(capacity)==E::none && bags.config(bag).value.max_slots==5);
        CHECK(bags.apply_config(capacity)==E::none);
        CHECK(bags.add_at(bag,"bread",1,4)==E::invalid_argument && bags.add(bag,"bread",1)==E::weight_limit);
        CHECK(bags.apply_config(InventoryCapacity{bag,6,600})==E::none);
        CHECK(bags.next_item_id()==watermark && bags.add_at(bag,"bread",1,5)==E::none);
        const auto after=bags.get_snapshot(bag).value;
        const auto* retained=after.find_item(original.id);
        CHECK(after.weight_g==600 && retained && retained->slot_index==3 && retained->quantity==2);
    }
    // 跨容器先填满已有堆，剩余整堆保留原编号，不额外发号。
    {
        InventoryManager bags;
        CHECK(bags.register_template(bread)==E::none);
        const auto left=bags.create(3,10000).value,right=bags.create(2,10000).value;
        CHECK(bags.add(left,"bread",25)==E::none && bags.add(right,"bread",18)==E::none);
        const auto original=bags.get_snapshot(left).value;
        const auto first=original.items.front().id, next=bags.next_item_id();
        const auto moved=bags.transfer(left,right,first,20,StackPolicy::merge);
        CHECK(moved && moved.value==first && bags.next_item_id()==next);
        const auto received=bags.get_snapshot(right).value;
        CHECK(received.find_item(first) && received.find_item(first)->quantity==18);
        CHECK(received.weight_g==7600 && received.can_stack(bread));
        // 目标只能再接收 2 个，不能留下部分合堆。
        CHECK(bags.transfer(left,right,original.items.back().id,5,StackPolicy::merge).error==E::slots_full);
        CHECK(bags.get_snapshot(right).value.weight_g==7600 && bags.get_snapshot(left).value.weight_g==1000);
        CHECK(bags.transfer(right,left,"bread",21)==E::none);
        CHECK(bags.get_snapshot(left).value.weight_g==5200 && bags.get_snapshot(right).value.weight_g==3400);

        const auto storage=bags.create_reserved(1,10000).value;
        CHECK(bags.exchange_reserved(right,storage,first,0,[]{return false;})==E::invalid_argument);
        CHECK(bags.get_snapshot(storage).value.items.empty() && bags.get_snapshot(right).value.weight_g==3400);
        CHECK(bags.exchange_reserved(right,left,first,0,[]{return true;})==E::invalid_argument);
        CHECK(bags.exchange_reserved(right,storage,first,0,[]{return true;})==E::none);
        CHECK(bags.remove(storage,first,1)==E::invalid_argument && bags.destroy_reserved(storage)==E::not_empty);
        CHECK(bags.exchange_reserved(right,storage,0,first,[]{return true;},1)==E::none);
        CHECK(bags.get_snapshot(right).value.items.front().slot_index==1);
        CHECK(bags.destroy_reserved(storage)==E::none);

        // 预检和提交都要检查所有容器，失败不得改写任何堆或重量。
        const auto watermark=bags.next_item_id();
        CHECK(bags.config("missing").error==E::unknown_definition);
        auto updated=bags.config("bread").value;
        updated.category="other";
        CHECK(bags.validate_config(updated)==E::invalid_argument && bags.apply_config(updated)==E::invalid_argument);
        updated.category=bread.category;
        updated.max_stack=19;
        CHECK(bags.validate_config(updated)==E::incompatible_items && bags.apply_config(updated)==E::incompatible_items);
        updated.max_stack=25;
        updated.unit_weight_g=400;
        CHECK(bags.validate_config(updated)==E::weight_limit && bags.apply_config(updated)==E::weight_limit);
        updated.unit_weight_g=300;
        CHECK(bags.validate_config(updated)==E::none);
        CHECK(bags.config("bread").value.unit_weight_g==200 && bags.config("bread").value.max_stack==20);
        CHECK(bags.get_snapshot(left).value.weight_g==5200 && bags.get_snapshot(right).value.weight_g==3400);
        CHECK(bags.apply_config(updated)==E::none);
        CHECK(bags.get_snapshot(left).value.weight_g==7800 && bags.get_snapshot(right).value.weight_g==5100);
        CHECK(bags.add(right,"bread",8)==E::none);
        const auto after=bags.get_snapshot(right).value;
        CHECK(after.weight_g==7500 && after.items.size()==1 && after.items.front().quantity==25);
        CHECK(after.items.front().id==first && after.items.front().slot_index==1 && bags.next_item_id()==watermark);
    }

    // 固定随机种子验证拆分、合并与转移不增发物品。
    auto x=m.create(64,100000).value,y=m.create(64,100000).value;
    CHECK(m.add(x,"bread",100)==E::none);
    std::mt19937 rng(42);
    for(int step=0;step<2000;++step){
        auto from=(rng()%2)?x:y,to=from==x?y:x;
        auto snapshot=m.get_snapshot(from).value;
        if(!snapshot.items.empty()){
            auto i=snapshot.items[rng()%snapshot.items.size()];
            auto q=1+rng()%i.quantity;
            switch(rng()%3){
                case 0: m.transfer(from,to,i.id,q);break;
                case 1: m.split(from,i.id,q);break;
                case 2: m.merge(from,i.id,snapshot.items[rng()%snapshot.items.size()].id);break;
            }
        }
        std::set<ItemId> ids;std::uint64_t total=0;
        for(auto bag:{x,y}){
            auto state=m.get_snapshot(bag).value;std::uint64_t local=0;std::set<uint32_t> slots;
            for(auto i:state.items){CHECK(i.quantity>0 && i.quantity<=20 && ids.insert(i.id).second&&i.slot_index<state.max_slots&&slots.insert(i.slot_index).second);local+=i.quantity;}
            CHECK(state.weight_g==local*200 && state.items.size()<=state.max_slots);total+=local;
        }
        CHECK(total==100);
    }
    InventoryManager fresh;
    CHECK(fresh.register_template(bread)==E::none&&fresh.register_template(sword)==E::none);
    auto saved=m.capture();
    auto broken=saved;
    broken.containers.at(x).weight_g++;
    InventoryError restore_error{};
    CHECK(!fresh.restore(broken,&restore_error)&&restore_error==E::invalid_argument);
    auto& nonempty=broken.containers.at(saved.containers.at(x).items.empty()?y:x);
    nonempty.items.push_back(nonempty.items.front());
    broken.containers.at(x).weight_g--;
    CHECK(!fresh.restore(broken,&restore_error)&&restore_error==E::invalid_item);
    broken=saved;
    broken.claimed.insert(x);
    broken.reserved.insert(x);
    CHECK(!fresh.restore(broken,&restore_error)&&restore_error==E::invalid_inventory);
    broken=saved;
    broken.next_item=1;
    CHECK(!fresh.restore(broken,&restore_error)&&restore_error==E::invalid_item);
    CHECK(fresh.capture().containers.empty()&&fresh.next_item_id()==1);
    CHECK(fresh.restore(saved,&restore_error)&&restore_error==InventoryError::none);
    CHECK(fresh.next_item_id()==m.next_item_id());
    CHECK(fresh.get_snapshot(x).value.weight_g==m.get_snapshot(x).value.weight_g);
    CHECK(fresh.create(2,0).value==saved.next_container);
    std::cout<<"inventory core passed\n";
}
