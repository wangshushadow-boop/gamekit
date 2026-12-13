#include "gamekit/equipment/equipment.hpp"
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
    CHECK(g.change(10,1,Operation::equip,{1,"panel"})==E::incompatible_slot);
    CHECK(g.change(10,0,Operation::equip,{1,"panel"})==E::none);
    CHECK(g.change(20,0,Operation::equip,{1,"panel"})==E::invalid_item);
    CHECK(g.change(10,0,Operation::swap,{2,"panel"},[](auto,auto){return false;})==E::rejected);
    try{g.change(10,0,Operation::swap,{2,"panel"},[](auto,auto)->bool{throw 1;});return 1;}catch(int){}
    CHECK(g.get_loadout(10)[0].item==1);
    CHECK(g.change(20,0,Operation::equip,{2,"panel"})==E::none);
    CHECK(g.configure({{"roof",{"wood"}},{"mast",{"antenna"}}})==E::incompatible_slot);
    CHECK(g.change(10,0,Operation::swap)==E::invalid_item);
    CHECK(g.change(10,0,Operation::unequip,{3,"panel"})==E::invalid_item);
    CHECK(g.change(10,0,Operation::swap,{3,"panel"},[](ItemId old,const EquipmentDefinition* d){
        return old==1 && d && d->modifiers.front().value==3;
    })==E::none);
    CHECK(g.configure({{"mast",{"antenna"}},{"roof",{"solar"}}},true)==E::incompatible_slot);
    CHECK(g.configure({{"roof",{"solar"}},{"mast",{"antenna"}}},true)==E::none);
    auto saved=g.capture();
    saved.owners.at(20)=saved.owners.at(10);
    EquipmentError restore_error{};
    CHECK(!restored.restore(saved,&restore_error)&&restore_error==E::invalid_item&&restored.get_loadout(10).empty());
    saved=g.capture();
    saved.slots[1]="other";
    CHECK(!restored.restore(saved,&restore_error)&&restore_error==E::incompatible_slot);
    CHECK(restored.restore(g.capture(),&restore_error)&&restore_error==EquipmentError::none&&restored.capture()==g.capture());
    // 恢复后的实例占用索引必须同时阻止重复装备并允许卸下后复用。
    CHECK(restored.attach(30)==E::none);
    CHECK(restored.change(30,0,Operation::equip,{2,"panel"})==E::invalid_item);
    CHECK(restored.change(20,0,Operation::unequip)==E::none&&restored.detach(20)==E::none);
    CHECK(restored.change(30,0,Operation::equip,{2,"panel"})==E::none);
    CHECK(g.get_loadout(20)[0].item==2);
}
