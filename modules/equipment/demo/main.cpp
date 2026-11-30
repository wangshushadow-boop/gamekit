#include "gamekit/equipment/equipment_manager.hpp"
#include "gamekit/equipment/template_loader.hpp"
#include "gamekit/character/template_loader.hpp"
#include "gamekit/inventory/template_loader.hpp"
#include <iostream>
using namespace gamekit;
int main(int argc,char** argv){
    if(argc!=4)return 1;
    character::CharacterManager c;inventory::InventoryManager i;equipment::EquipmentManager e(c,i);
    auto cd=character::load_template(argv[1]);auto item=inventory::load_template(argv[2]);auto ed=equipment::load_template(argv[3]);
    if(!cd||!item||!ed||c.register_template(cd.value)!=character::CharacterError::none||
       i.register_template(item.value)!=inventory::InventoryError::none||e.register_template(ed.value)!=equipment::EquipmentError::none)return 1;
    auto id=c.create(cd.value.id);auto bag=i.create(4,10000);
    if(!id||!bag||i.add(bag.value,item.value.id,1)!=inventory::InventoryError::none)return 1;
    auto sword=i.get_snapshot(bag.value).value.items[0].id;
    using E=equipment::EquipmentError;using S=equipment::Slot;
    auto show=[&]{std::cout<<"攻击: "<<c.get_snapshot(id.value).value.effective_attributes.attack
        <<" 背包物品堆数: "<<i.get_snapshot(bag.value).value.items.size()<<'\n';};
    if(e.attach(id.value,bag.value)!=E::none)return 1;show();
    if(e.equip(id.value,S::main_hand,sword)!=E::none)return 1;show();
    if(e.unequip(id.value,S::main_hand)!=E::none)return 1;show();
    return e.detach(id.value)==E::none?0:1;
}
