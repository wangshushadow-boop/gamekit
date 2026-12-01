#include "nautilus/nautilus_api.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
    CHECK(argc==2);
    nautilus_context* ctx=NULL;
    CHECK(nautilus_create(argv[1],42,&ctx)==0&&ctx);
    nautilus_snapshot state;CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.actors[0].attack==5);
    CHECK(sizeof(state)==432&&sizeof(nautilus_save_header)==80&&sizeof(nautilus_bush)==32);
    uint32_t steps=0;
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_INTERACT)==0);
    CHECK(nautilus_update(ctx,20,&steps)==0&&steps==1);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.berries==1);
    nautilus_save_header save;nautilus_bush bushes[8];
    CHECK(nautilus_get_bushes(ctx,NULL,0)==NAUTILUS_BUFFER_TOO_SMALL);
    CHECK(nautilus_save(ctx,&save,bushes,8)==0&&save.berries==1);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_PLANT)==0);
    CHECK(nautilus_update(ctx,20,&steps)==0);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.bush_count==2);
    nautilus_save_header bad=save;bad.hp=0;
    CHECK(nautilus_restore(ctx,&bad,bushes,save.bush_count)==NAUTILUS_INVALID_SAVE);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.bush_count==2);
    CHECK(nautilus_restore(ctx,&save,bushes,save.bush_count)==0);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.bush_count==1&&state.berries==1);
    CHECK(nautilus_pause(ctx)==0);
    CHECK(nautilus_update(ctx,10,&steps)==0&&steps==0);
    CHECK(nautilus_update(ctx,-1,&steps)==NAUTILUS_INVALID_ARGUMENT);
    nautilus_shop_state shop;CHECK(nautilus_get_shop(ctx,&shop)==0&&shop.gold==20);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_SELL_BERRY)==0&&nautilus_update(ctx,20,&steps)==0);
    CHECK(nautilus_get_shop(ctx,&shop)==0&&shop.gold==23);
    nautilus_save_v2_header v2;CHECK(nautilus_save_v2(ctx,&v2,bushes,8)==0&&v2.base.version==2&&v2.gold==23);
    v2.gold=99999;CHECK(nautilus_restore_v2(ctx,&v2,bushes,v2.base.bush_count)==NAUTILUS_INVALID_SAVE);
    CHECK(nautilus_get_shop(ctx,&shop)==0&&shop.gold==23);
    v2.gold=23;CHECK(nautilus_restore_v2(ctx,&v2,bushes,v2.base.bush_count)==0);
    CHECK(nautilus_get_shop(ctx,&shop)==0&&shop.gold==23);
    nautilus_home_state home;CHECK(nautilus_get_home(ctx,&home)==0&&home.player_id==1&&home.planet_id==1);
    CHECK(sizeof(home)==216&&sizeof(nautilus_save_v3_header)==208&&sizeof(nautilus_building)==64);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_GATHER_WOOD)==0&&nautilus_update(ctx,20,&steps)==0);
    CHECK(nautilus_get_home(ctx,&home)==0&&home.wood==1);
    nautilus_save_v3_header v3;nautilus_building buildings[8];
    CHECK(nautilus_save_v3(ctx,&v3,bushes,8,buildings,8)==0&&v3.base.base.version==3&&v3.wood==1);
    v3.planet_id=2;CHECK(nautilus_restore_v3(ctx,&v3,bushes,v3.base.base.bush_count,buildings,v3.building_count)==NAUTILUS_INVALID_SAVE);
    CHECK(nautilus_get_home(ctx,&home)==0&&home.wood==1&&home.planet_id==1);
    v3.planet_id=1;CHECK(nautilus_restore_v3(ctx,&v3,bushes,v3.base.base.bush_count,buildings,v3.building_count)==0);
    nautilus_destroy(ctx);puts("Nautilus C ABI passed");
}
