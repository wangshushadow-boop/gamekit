#include "gamekit/inventory/inventory_manager.hpp"
#include "gamekit/inventory/template_loader.hpp"
#include <iostream>
using namespace gamekit::inventory;
int main(int argc,char** argv){
    if(argc!=2)return 1;
    InventoryManager m;
    for(auto file:{"example.yaml","bread.yaml"}){
        auto d=load_template(std::filesystem::path(argv[1])/file);
        if(!d || m.register_template(d.value)!=InventoryError::none)return 1;
    }
    auto a=m.create(8,20000),b=m.create(8,20000);
    if(!a || !b || m.add(a.value,"bread",25)!=InventoryError::none)return 1;
    auto before=m.get_snapshot(a.value);
    if(!before || !m.transfer(a.value,b.value,before.value.items.front().id,5))return 1;
    for(auto id:{a.value,b.value}){
        auto s=m.get_snapshot(id).value;
        std::cout<<"背包 "<<id<<" 重量 "<<s.weight_g<<" g\n";
        for(auto i:s.items)std::cout<<i.definition_id<<" x "<<i.quantity<<'\n';
    }
}
