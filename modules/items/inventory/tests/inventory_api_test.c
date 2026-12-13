#include "gamekit/inventory/inventory_api.h"
#ifdef GAMEKIT_INVENTORY_YAML
#include "gamekit/inventory/inventory_yaml_api.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
    inventory_context* c=inventory_create_context();CHECK(c);
#ifdef GAMEKIT_INVENTORY_YAML
    CHECK(argc==2);
    CHECK(inventory_load_template(c,argv[1])==INVENTORY_OK);
#else
    (void)argc;
    (void)argv;
    CHECK(inventory_register_template(c,"bread","Bread","food",20,200)==INVENTORY_OK);
#endif
    CHECK(inventory_register_template(c,"bread","Bread","food",20,200)==INVENTORY_DUPLICATE_DEFINITION);
    inventory_id a=0,b=0;CHECK(inventory_create(c,4,10000,&a)==0 && inventory_create(c,1,1000,&b)==0);
    CHECK(inventory_add(c,a,"bread",25)==0);
    inventory_info info;CHECK(inventory_get_info(c,a,&info)==0 && info.used_slots==2 && info.weight_g==5000);
    CHECK(inventory_get_item_stride()==88);
    inventory_item_snapshot rows[4]={{0}};
    CHECK(inventory_get_items(c,a,1,rows)==INVENTORY_BUFFER_TOO_SMALL && rows[0].id==0);
    CHECK(inventory_get_items(c,a,4,rows)==0 && rows[0].quantity==20 && !strcmp(rows[0].definition_id,"bread"));
    inventory_item_id id=rows[0].id,out=0;
    CHECK(rows[1].slot_index==1&&inventory_move_item(c,a,id,a,3)==INVENTORY_OK);
    CHECK(!inventory_get_items(c,a,4,rows)&&rows[0].slot_index==3);
    CHECK(inventory_transfer(c,a,b,id,6,&out)==INVENTORY_WEIGHT_LIMIT && out==0);
    CHECK(inventory_transfer(c,a,b,id,5,&out)==0 && out!=id);
    CHECK(inventory_get_items(c,b,4,rows)==0 && rows[0].id==out && rows[0].quantity==5);
    CHECK(inventory_remove(c,b,out,5)==0 && inventory_destroy(c,b)==0);
    CHECK(inventory_split(c,a,id,2,&out)==0 && inventory_merge(c,a,out,id)==0);
    CHECK(inventory_destroy(c,a)==INVENTORY_NOT_EMPTY);
    inventory_destroy_context(c);puts("inventory C API passed");
}
