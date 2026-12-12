#include "gamekit/equipment/equipment_manager.hpp"
#include <iostream>
using namespace gamekit::equipment;
using E=EquipmentError;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return 1;}}while(false)
int main(){
    EquipmentManager g,restored;
    EquipmentDefinition panel{1,"solar","panel","roof",{{"power",ModifierOperation::add,3}}};
    for(auto* m:{&g,&restored}){
        CHECK(m->configure({{"roof",{"solar"}},{"roof",{"antenna"}}})==E::invalid_argument);
        CHECK(m->configure({{"roof",{"solar"}},{"mast",{"antenna"}}})==E::none);
        CHECK(m->register_template(panel,"antenna")==E::incompatible_slot);
        CHECK(m->register_template(panel,"solar")==E::none);
    }
    CHECK(g.attach(10)==E::none&&g.attach(20)==E::none);
    CHECK(g.change(10,1,{1,"panel"},false)==E::incompatible_slot);
    CHECK(g.change(10,0,{1,"panel"},false)==E::none);
    CHECK(g.change(20,0,{1,"panel"},false)==E::invalid_item);
    CHECK(g.change(10,0,{2,"panel"},true,[](auto){return false;})==E::rejected);
    try{g.change(10,0,{2,"panel"},true,[](auto)->bool{throw 1;});return 1;}catch(int){}
    CHECK(g.get_loadout(10)->at(0).item==1);
    CHECK(g.change(20,0,{2,"panel"},false)==E::none);
    CHECK(g.configure({{"roof",{"wood"}},{"mast",{"antenna"}}})==E::incompatible_slot);
    auto saved=g.capture();
    saved.at(20)=saved.at(10);
    EquipmentError restore_error{};
    CHECK(!restored.restore(saved,&restore_error)&&restore_error==E::invalid_item&&!restored.get_loadout(10));
    CHECK(restored.restore(g.capture(),&restore_error)&&restore_error==EquipmentError::none&&restored.capture()==g.capture());
    CHECK(restored.change(20,0,{},true)==E::none&&restored.detach(20)==E::none);
}
