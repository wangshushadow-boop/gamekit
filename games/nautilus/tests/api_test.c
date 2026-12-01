#include "nautilus/nautilus_api.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
    CHECK(argc==2);
    nautilus_context* ctx=NULL;
    CHECK(nautilus_create_universe(argv[1],42,11,22,0,&ctx)==NAUTILUS_INVALID_ARGUMENT&&!ctx);
    CHECK(nautilus_create_universe(argv[1],42,11,22,NAUTILUS_FOREST,&ctx)==0&&ctx);
    nautilus_snapshot state;CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.actors[0].attack==5);
    CHECK(sizeof(state)==432&&sizeof(nautilus_bush)==32);
    nautilus_universe_state u;CHECK(nautilus_get_universe(ctx,&u)==0&&u.home_planet_id==22&&u.planet_count>100);
    nautilus_planet_record* planets=calloc(u.planet_count,sizeof(*planets));CHECK(planets);
    CHECK(nautilus_get_planets(ctx,NULL,0)==NAUTILUS_BUFFER_TOO_SMALL);
    CHECK(nautilus_get_planets(ctx,planets,u.planet_count)==0);
    uint64_t target=0;
    for(uint32_t i=0;i<u.planet_count;i++)if(planets[i].status==NAUTILUS_UNCLAIMED&&planets[i].style==NAUTILUS_OCEAN){target=planets[i].planet_id;break;}
    CHECK(target);free(planets);
    uint32_t steps=0;
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_INTERACT)==0);
    CHECK(nautilus_update(ctx,20,&steps)==0&&steps==1);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.berries==1);
    CHECK(nautilus_get_bushes(ctx,NULL,0)==NAUTILUS_BUFFER_TOO_SMALL);
    uint32_t size=0,written=0;CHECK(nautilus_save_universe(ctx,NULL,0,&size)==0&&size);
    char* saved=malloc(size);CHECK(saved);
    CHECK(nautilus_save_universe(ctx,saved,size-1,&written)==NAUTILUS_BUFFER_TOO_SMALL);
    CHECK(nautilus_save_universe(ctx,saved,size,&written)==0&&written==size);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_PLANT)==0&&nautilus_update(ctx,20,&steps)==0);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.bush_count==2);
    const char* bad="schema_version: 999";
    CHECK(nautilus_restore_universe(ctx,bad,(uint32_t)strlen(bad))==NAUTILUS_INVALID_SAVE);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.bush_count==2);
    CHECK(nautilus_restore_universe(ctx,saved,size)==0);free(saved);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.bush_count==1&&state.berries==1);
    CHECK(nautilus_pause(ctx)==0&&nautilus_update(ctx,10,&steps)==0&&steps==0);
    CHECK(nautilus_update(ctx,-1,&steps)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_SELL_BERRY)==0&&nautilus_update(ctx,20,&steps)==0);
    nautilus_shop_state shop;CHECK(nautilus_get_shop(ctx,&shop)==0&&shop.gold==23);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_GATHER_WOOD)==0&&nautilus_update(ctx,20,&steps)==0);
    nautilus_home_state home;CHECK(nautilus_get_home(ctx,&home)==0&&home.player_id==11&&home.planet_id==22&&home.wood==1);
    CHECK(sizeof(home)==56&&sizeof(nautilus_building)==64);
    CHECK(nautilus_travel(ctx,target,NAUTILUS_RELOCATE)==0);
    CHECK(nautilus_get_home(ctx,&home)==0&&home.planet_id==target&&home.wood==1);
    CHECK(nautilus_get_shop(ctx,&shop)==0&&shop.gold==23);
    nautilus_planet_state planet;CHECK(nautilus_get_planet(ctx,&planet)==0&&planet.style==NAUTILUS_OCEAN&&planet.resource_count==16);
    CHECK(sizeof(planet)==32&&nautilus_get_terrain(ctx,NULL,0)==NAUTILUS_BUFFER_TOO_SMALL);
    nautilus_resource nodes[16];CHECK(nautilus_get_resources(ctx,nodes,16)==0);
    nautilus_weather_state climate;CHECK(nautilus_get_weather(ctx,target,&climate)==0&&climate.remaining_s>0);
    CHECK(nautilus_travel(ctx,target,NAUTILUS_ABANDON)==0);
    CHECK(nautilus_get_universe(ctx,&u)==0&&u.home_planet_id==0&&u.current_planet_id==target);
    nautilus_destroy(ctx);puts("Nautilus current universe C ABI passed");
}
