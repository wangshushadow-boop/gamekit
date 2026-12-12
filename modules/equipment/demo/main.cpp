#include "gamekit/equipment/equipment_manager.hpp"
#include "gamekit/equipment/template_loader.hpp"
#include <iostream>
using namespace gamekit::equipment;
int main(int argc,char** argv){
    if(argc!=3)return 1;
    auto rules=load_layout(argv[1]);
    auto d=load_template(argv[2]);
    EquipmentManager gear;
    using E=EquipmentError;
    if(!rules||!d||gear.configure(rules.value)!=E::none||
       gear.register_template(d.value,"weapon")!=E::none||gear.attach(1)!=E::none||
       gear.change(1,0,{42,d.value.item_definition_id},false)!=E::none)return 1;
    std::cout<<d.value.slot<<" = "<<gear.get_loadout(1)->front().definition<<'\n';
    return 0;
}
