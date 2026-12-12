#include "nautilus/nautilus_api.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* 注入阻挡提供者，验证查询真实执行。 */
static int32_t block_all(void* user,const double* segment,const double* shapes,uint32_t count,double radius,double margin,int32_t escape){
    int* calls=user;
    if(segment&&shapes&&count>0&&radius>0&&margin>=0&&escape==1)(*calls)++;
    return 1;
}
/* 提供者控制实际运动；只读探测不使用此回调。 */
static int32_t stop_surface(void* user,const gamekit_surface_motion_request* q,const double* shapes,uint32_t count,gamekit_surface_motion_result* out){
    (void)shapes;(void)count;
    ++*(int*)user;memcpy(out->p,q->p,sizeof(out->p));memcpy(out->f,q->f,sizeof(out->f));out->blocked=1;return 0;
}
static int32_t test_vertical(void* user,double height,double speed,double gravity,double dt,double out[2]){
    (void)user;(void)height;(void)speed;(void)gravity;(void)dt;out[0]=.25;out[1]=0;return 0;
}
int main(int argc,char** argv){
    CHECK(argc==2);
    nautilus_context* ctx=NULL;
    nautilus_context* blocked=NULL;int calls=0;uint32_t blocked_steps=0;
    CHECK(nautilus_create_universe(argv[1],42,11,22,NAUTILUS_FOREST,0,&blocked)==0);
    nautilus_snapshot before_block,after_block;CHECK(nautilus_get_snapshot(blocked,&before_block)==0);
    nautilus_actor *before=calloc(before_block.actor_count,sizeof(*before)),*after=calloc(before_block.actor_count,sizeof(*after));
    CHECK(before&&after&&nautilus_get_actors(blocked,before,before_block.actor_count)==0);
    CHECK(nautilus_set_spatial_query(blocked,block_all,&calls)==0);
    CHECK(nautilus_submit_input(blocked,1,0,0,0)==0&&nautilus_update(blocked,100,&blocked_steps)==0&&calls>0);
    CHECK(nautilus_get_snapshot(blocked,&after_block)==0);
    CHECK(nautilus_get_actors(blocked,after,before_block.actor_count)==0);
    for(uint32_t i=0;i<before_block.actor_count;i++)CHECK(after[i].p.x==before[i].p.x&&after[i].p.y==before[i].p.y&&after[i].p.z==before[i].p.z);
    CHECK(nautilus_set_spatial_query(blocked,NULL,NULL)==0&&nautilus_update(blocked,100,&blocked_steps)==0);
    CHECK(nautilus_get_snapshot(blocked,&after_block)==0&&nautilus_get_actors(blocked,after,before_block.actor_count)==0&&after[0].p.z<-.001);
    /* 切换运动提供者后，核心不得自行推进同一位置。 */
    memcpy(before,after,before_block.actor_count*sizeof(*before));calls=0;
    CHECK(nautilus_set_motion_provider(blocked,stop_surface,NULL,&calls)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(nautilus_set_motion_provider(blocked,stop_surface,test_vertical,&calls)==0);
    CHECK(nautilus_update(blocked,20,&blocked_steps)==0&&calls>0);
    CHECK(nautilus_get_actors(blocked,after,before_block.actor_count)==0);
    CHECK(after[0].p.x==before[0].p.x&&after[0].p.y==before[0].p.y&&after[0].p.z==before[0].p.z);
    CHECK(nautilus_submit_input(blocked,0,0,0,NAUTILUS_JUMP)==0&&nautilus_update(blocked,20,&blocked_steps)==0);
    CHECK(nautilus_get_snapshot(blocked,&after_block)==0&&after_block.height==.25);
    CHECK(nautilus_set_motion_provider(blocked,NULL,NULL,NULL)==0);
    free(before);free(after);
    nautilus_destroy(blocked);
    CHECK(nautilus_create_universe(argv[1],42,11,22,0,0,&ctx)==NAUTILUS_INVALID_ARGUMENT&&!ctx);
    CHECK(nautilus_create_universe(argv[1],42,11,22,NAUTILUS_FOREST,0,&ctx)==0&&ctx);
    uint32_t scenery_count=0;
    CHECK(nautilus_get_scenery(ctx,NULL,0,&scenery_count)==0&&scenery_count>100);
    nautilus_scenery* scenery=calloc(scenery_count,sizeof(*scenery));CHECK(scenery);
    CHECK(nautilus_get_scenery(ctx,scenery,scenery_count-1,&scenery_count)==NAUTILUS_BUFFER_TOO_SMALL);
    CHECK(nautilus_get_scenery(ctx,scenery,scenery_count,&scenery_count)==0);
    CHECK(scenery[0].kind==NAUTILUS_SCENERY_HOME_WALL&&scenery[0].radius_m>0&&scenery[1].kind==NAUTILUS_SCENERY_HOME_WALL);
    free(scenery);
    nautilus_snapshot state;CHECK(nautilus_get_snapshot(ctx,&state)==0);
    CHECK(sizeof(state)==128&&offsetof(nautilus_snapshot,dodge_phase)==120&&sizeof(nautilus_bush)==40&&sizeof(nautilus_resource)==48);
    nautilus_universe_state u;CHECK(nautilus_get_universe(ctx,&u)==0&&u.home_planet_id==22&&u.planet_count>100);
    nautilus_planet_record* planets=calloc(u.planet_count,sizeof(*planets));CHECK(planets);
    CHECK(nautilus_get_planets(ctx,NULL,0)==NAUTILUS_BUFFER_TOO_SMALL);
    CHECK(nautilus_get_planets(ctx,planets,u.planet_count)==0);
    uint64_t target=0;
    for(uint32_t i=0;i<u.planet_count;i++)if(planets[i].status==NAUTILUS_UNCLAIMED&&planets[i].style==NAUTILUS_OCEAN){target=planets[i].planet_id;break;}
    CHECK(target);free(planets);
    nautilus_player_attributes attributes;
    CHECK(nautilus_get_player_attributes(ctx,&attributes)==0);
    CHECK(attributes.health==30&&attributes.max_health==30&&attributes.attack==4&&attributes.defense==0);
    CHECK(attributes.stamina==300&&attributes.max_stamina==300&&attributes.movement_speed_mps>2.0f);
    nautilus_player_inventory_state inventory;
    nautilus_player_item rows[80];
    CHECK(nautilus_get_player_inventory(ctx,&inventory,NULL,0)==0);
    CHECK(inventory.gold==20&&inventory.bag_slots==30&&inventory.bag_count==3&&inventory.item_count==1);
    CHECK(nautilus_get_player_inventory(ctx,&inventory,rows,80)==0);
    CHECK(rows[0].slot==NAUTILUS_BAG_ITEM&&strcmp(rows[0].definition_id,"nautilus_tool")==0&&rows[0].quantity==1);
    const uint64_t basic_tool=rows[0].id;
    CHECK(nautilus_equip_item(ctx,basic_tool,NAUTILUS_SLOT_MAIN_HAND)==0);
    uint32_t steps=0;
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_INTERACT)==0);
    CHECK(nautilus_update(ctx,20,&steps)==0&&steps==1);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.berries==1);
    CHECK(nautilus_get_player_inventory(ctx,&inventory,rows,1)==NAUTILUS_BUFFER_TOO_SMALL);
    CHECK(inventory.item_count==2&&inventory.bag_used==1);
    CHECK(nautilus_get_player_inventory(ctx,&inventory,rows,80)==0);
    CHECK(rows[0].slot==NAUTILUS_BAG_ITEM&&strcmp(rows[0].definition_id,"nautilus_berry")==0&&rows[0].quantity==1);
    CHECK(rows[1].id==basic_tool&&rows[1].slot==NAUTILUS_SLOT_MAIN_HAND);
    CHECK(nautilus_get_bushes(ctx,NULL,0)==NAUTILUS_BUFFER_TOO_SMALL);
    uint32_t size=1;const char* bytes=NULL;
    CHECK(nautilus_capture_save(NULL,&bytes,&size)==NAUTILUS_INVALID_ARGUMENT&&!bytes&&!size);
    CHECK(nautilus_capture_save(ctx,&bytes,&size)==NAUTILUS_OK&&bytes&&size);
    char* saved=malloc(size);CHECK(saved);memcpy(saved,bytes,size);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_PLANT)==0&&nautilus_update(ctx,20,&steps)==0);
    CHECK(nautilus_get_snapshot(ctx,&state)==0&&state.bush_count==2);
    CHECK(memcmp(bytes,saved,size)==0);
    uint32_t latest=0;
    CHECK(nautilus_capture_save(ctx,&bytes,&latest)==NAUTILUS_OK&&latest);
    CHECK(size!=latest||memcmp(bytes,saved,size)!=0);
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
    nautilus_destroy(ctx);ctx=NULL;
    CHECK(nautilus_create_universe(argv[1],42,11,22,NAUTILUS_FOREST,0,&ctx)==0);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_EQUIP_BASIC_TOOL)==0&&nautilus_update(ctx,20,&steps)==0);
    CHECK(nautilus_submit_input(ctx,0,0,0,NAUTILUS_BUY_TOOL)==0&&nautilus_update(ctx,20,&steps)==0);
    CHECK(nautilus_get_player_inventory(ctx,&inventory,rows,80)==0&&inventory.item_count==2&&inventory.bag_used==1&&inventory.gold==5);
    CHECK(rows[0].slot==NAUTILUS_BAG_ITEM&&strcmp(rows[0].definition_id,"nautilus_steel_tool")==0);
    const uint64_t steel_tool=rows[0].id,old_tool=rows[1].id;
    CHECK(rows[0].target_slot==NAUTILUS_SLOT_MAIN_HAND);
    CHECK(nautilus_move_item(ctx,steel_tool,2,14)==0);
    CHECK(nautilus_rename_bag(ctx,2,"Weapons")==0);
    CHECK(nautilus_equip_item(ctx,steel_tool,NAUTILUS_SLOT_HEAD)==NAUTILUS_DENIED);
    CHECK(nautilus_get_player_attributes(ctx,&attributes)==0&&attributes.attack==5);
    CHECK(nautilus_get_player_inventory(ctx,&inventory,rows,80)==0&&rows[0].id==steel_tool&&rows[0].slot==NAUTILUS_BAG_ITEM&&rows[0].bag_index==2&&rows[0].slot_index==14);
    CHECK(nautilus_equip_item(ctx,steel_tool,NAUTILUS_SLOT_MAIN_HAND)==0);
    CHECK(nautilus_get_player_inventory(ctx,&inventory,rows,80)==0&&inventory.item_count==2&&inventory.bag_used==1);
    CHECK(rows[0].id==old_tool&&rows[0].slot==NAUTILUS_BAG_ITEM&&rows[0].bag_index==2&&rows[0].slot_index==14);
    CHECK(rows[1].id==steel_tool&&rows[1].slot==NAUTILUS_SLOT_MAIN_HAND);
    CHECK(nautilus_get_player_attributes(ctx,&attributes)==0&&attributes.attack==9);
    CHECK(nautilus_unequip_slot(ctx,NAUTILUS_SLOT_MAIN_HAND,1,29)==0);
    CHECK(nautilus_get_player_inventory(ctx,&inventory,rows,80)==0&&rows[0].id==steel_tool&&rows[0].bag_index==1&&rows[0].slot_index==29);
    CHECK(nautilus_equip_item(ctx,steel_tool,NAUTILUS_SLOT_MAIN_HAND)==0);
    CHECK(nautilus_get_player_attributes(ctx,&attributes)==0&&attributes.attack==9);
    nautilus_destroy(ctx);puts("Nautilus current universe and player panel C ABI passed");
}
