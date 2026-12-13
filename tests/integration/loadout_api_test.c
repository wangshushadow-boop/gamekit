#include "gamekit/composition/loadout_api.h"
#include "gamekit/inventory/inventory_yaml_api.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
    CHECK(argc==4);character_context* c=character_create_context();inventory_context* i=inventory_create_context();
    CHECK(c&&i);equipment_context* e=equipment_create_context(c,i);CHECK(e);
    CHECK(character_load_template(c,argv[1])==0);
    CHECK(inventory_load_template(i,argv[2])==0);
    CHECK(equipment_load_template(e,argv[3])==0);
    const character_id id=1;inventory_id bag=0;
    CHECK(character_create(c,id,"infantry_basic",NULL)==0);
    CHECK(inventory_create(i,1,5000,&bag)==0);
    CHECK(inventory_add(i,bag,"iron_sword",1)==0);
    inventory_item_snapshot item;CHECK(inventory_get_items(i,bag,1,&item)==0);
    CHECK(equipment_attach(e,id,bag)==0);
    CHECK(equipment_equip(e,id,EQUIPMENT_HEAD,item.id)==EQUIPMENT_INCOMPATIBLE_SLOT);
    CHECK(equipment_equip(e,id,EQUIPMENT_MAIN_HAND,item.id)==0);
    character_snapshot snapshot;CHECK(character_get_snapshots(c,&id,1,&snapshot)==0);
    float base,attack;CHECK(!character_get_value(c,id,CHARACTER_BASE,"attack",&base));
    CHECK(!character_get_value(c,id,CHARACTER_EFFECTIVE,"attack",&attack)&&attack==base+8);
    equipment_loadout loadout;CHECK(equipment_get_loadout_stride()==72);
    CHECK(equipment_get_loadout(e,id,&loadout)==0&&loadout.items[0]==item.id);
    CHECK(equipment_destroy_context(e)==EQUIPMENT_NOT_EMPTY);
    CHECK(equipment_unequip(e,id,EQUIPMENT_MAIN_HAND)==0);
    CHECK(!character_get_value(c,id,CHARACTER_EFFECTIVE,"attack",&attack)&&attack==base);
    inventory_item_snapshot returned;CHECK(inventory_get_items(i,bag,1,&returned)==0&&returned.id==item.id);
    CHECK(equipment_detach(e,id)==0&&equipment_destroy_context(e)==0);
    character_destroy_context(c);inventory_destroy_context(i);puts("equipment C API passed");
}
