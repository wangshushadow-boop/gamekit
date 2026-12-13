#include "gamekit/equipment/equipment_manager.hpp"
#include <chrono>
#include <iostream>
using namespace gamekit::equipment;
int main(){
    using E=EquipmentError;
    EquipmentManager g;
    if(g.apply_config({{"drive",{"motor"}}})!=E::none||
       g.register_template({1,"engine","motor","drive",{}},"motor")!=E::none)return 1;
    constexpr uint64_t n=100000;
    for(uint64_t i=1;i<=n;++i)if(g.attach(i)!=E::none)return 1;
    auto start=std::chrono::steady_clock::now();
    for(int k=0;k<10;++k)for(uint64_t i=1;i<=n;++i){
        if(g.change(i,0,Operation::equip,{i,"motor"})!=E::none||g.change(i,0,Operation::swap,{n+i,"motor"})!=E::none||
           g.get_loadout(i).front().item!=n+i||g.change(i,0,Operation::unequip)!=E::none)return 1;
    }
    std::cout<<"owners="<<n<<" changes="<<30*n<<" ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
}
