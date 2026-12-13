#include "gamekit/composition/loadouts.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
using namespace gamekit;
using Clock=std::chrono::steady_clock;
int main(){
    // 初始化不计时；测每个角色穿戴、换装、卸下与状态查询。
    for(int n:{100,1000,10000}){
        std::vector<double> times;
        character::CharacterManager c;inventory::InventoryManager i;composition::Loadouts e(c,i);
        character::CharacterDefinition d;d.id="soldier";d.name="士兵";d.attributes.set("attack",12);
        if(c.register_template(d)!=character::CharacterError::none)return 1;
        using IE=inventory::InventoryError;using E=composition::EquipmentError;
        constexpr uint32_t hand=0;using O=equipment::ModifierOperation;
        if(e.apply_config(equipment::Layout{{"main_hand",{"weapon"}}})!=E::none)return 1;
        if(i.register_template({1,"iron","铁剑","weapon",1,1500})!=IE::none||
           i.register_template({1,"steel","钢剑","weapon",1,2000})!=IE::none||
           e.register_template({1,"eq.iron","iron","main_hand",{{"attack",O::add,8}}})!=E::none||
           e.register_template({1,"eq.steel","steel","main_hand",{{"attack",O::add,15}}})!=E::none)return 1;
        struct Row{character::CharacterId id;inventory::ItemId iron,steel;};std::vector<Row> rows;
        for(int k=0;k<n;++k){
            const character::CharacterId id=k+1;
            if(c.create(id,"soldier")!=character::CharacterError::none)return 1;
            auto bag=i.create(2,10000);
            if(!bag||i.add(bag.value,"iron",1)!=IE::none||i.add(bag.value,"steel",1)!=IE::none||e.attach(id,bag.value)!=E::none)return 1;
            auto s=i.get_snapshot(bag.value).value;rows.push_back({id,s.items[0].id,s.items[1].id});
        }
        for(int sample=0;sample<30;++sample){
            auto start=Clock::now();
            for(auto r:rows){
                if(e.equip(r.id,hand,r.iron)!=E::none||e.swap(r.id,hand,r.steel)!=E::none||
                   e.unequip(r.id,hand)!=E::none||!e.get_loadout(r.id))return 1;
            }
            times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
        }
        std::sort(times.begin(),times.end());
        std::cout<<"characters="<<n<<" samples=30 p50="<<times[14]<<" p95="<<times[28]<<" p99="<<times[29]<<" ms\n";
        for(auto r:rows)if(e.detach(r.id)!=E::none)return 1;
    }
}
