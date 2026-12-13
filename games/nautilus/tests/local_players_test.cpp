#include "building_ids.hpp"
#include "local_game.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";std::exit(1);}}while(false)
using namespace nautilus;

static uint32_t count(const SurfaceScene::LocalView& view,std::string_view key){
    uint32_t total=0;
    for(const auto& item:view.inventory.items)if(item.definition_id==key)total+=item.quantity;
    return total;
}

static void warehouse_actions(const char* root){
    LocalGame g(root,42,101,22,1);
    g.grant_starter_items();
    const auto owner=g->primary_session();
    const auto initial=*g->player_view(owner);
    // 从查询与命令两个入口验证仓库状态，部分取出仍属于占用。
    CHECK(g->player_craft(owner,5,test_buildings::warehouse)==NAUTILUS_CRAFTED);
    CHECK(g->player_build(owner,6,test_buildings::warehouse,0)==NAUTILUS_PLACED);
    const auto warehouse=g->buildings()[0].id;
    nautilus_asset_access access{};BuildingActions actions{};
    auto refresh=[&]{CHECK(g->player_building_access(owner,warehouse,access,actions)==NAUTILUS_OK);};
    refresh();
    CHECK(actions.deposit&&!actions.withdraw&&actions.remove&&actions.upgrade&&!actions.start_job);
    CHECK(actions.change_scope[NAUTILUS_ASSET_PRIVATE]&&!actions.change_scope[NAUTILUS_ASSET_SHARED]);
    const auto berry=std::find_if(initial.inventory.items.begin(),initial.inventory.items.end(),[](const auto& item){
        return std::string_view(item.definition_id)=="nautilus_berry";
    });
    CHECK(berry!=initial.inventory.items.end());
    CHECK(g->player_facility(owner,7,warehouse,NAUTILUS_DEPOSIT,berry->id,3)==NAUTILUS_OK);
    refresh();
    CHECK(actions.withdraw&&!actions.remove&&!actions.upgrade&&!actions.change_scope[NAUTILUS_ASSET_PRIVATE]);
    CHECK(g->player_remove(owner,8,warehouse)==NAUTILUS_FACILITY_OCCUPIED);
    CHECK(g->player_upgrade(owner,9,warehouse,access.revision)==NAUTILUS_FACILITY_BUSY);
    CHECK(g->player_set_access(owner,10,warehouse,NAUTILUS_ASSET_PRIVATE,access.revision)==NAUTILUS_FACILITY_BUSY);
    std::vector<nautilus_player_item> stored;
    CHECK(g->player_warehouse_items(owner,warehouse,stored)==NAUTILUS_OK&&stored.size()==1);
    CHECK(g->player_facility(owner,11,warehouse,NAUTILUS_WITHDRAW,stored[0].id,1)==NAUTILUS_OK);
    refresh();CHECK(!actions.remove);
    CHECK(g->player_facility(owner,12,warehouse,NAUTILUS_WITHDRAW,stored[0].id,2)==NAUTILUS_OK);
    refresh();CHECK(actions.remove&&actions.upgrade);
}

int main(int argc,char** argv){
    if(argc==3&&std::string_view(argv[2])=="warehouse"){
        warehouse_actions(argv[1]);return 0;
    }
    CHECK(argc==2);
    LocalGame g(argv[1],42,101,22,1);
    g.grant_starter_items();
    auto owner=g->primary_session(),guest=g.create_test_player(202);
    CHECK(owner&&guest&&guest!=owner&&!g.create_test_player(0)&&!g.create_test_player(202));
    CHECK(g->player_view(owner)->self!=g->player_view(guest)->self);
    const auto initial=*g->player_view(owner);
    const auto initial_wood=count(initial,"nautilus_wood"),initial_seeds=count(initial,"nautilus_seed");
    CHECK(count(*g->player_view(guest),"nautilus_wood")==initial_wood);
    CHECK(g->submit_player(guest,1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(g->submit_player(owner,1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(g.update(20)==1);
    CHECK(count(*g->player_view(owner),"nautilus_wood")+count(*g->player_view(guest),"nautilus_wood")==2*initial_wood+1);
    CHECK(g->player_craft(owner,2,test_buildings::bench)==NAUTILUS_CRAFTED);
    CHECK(g->player_build(owner,3,test_buildings::bench,0)==NAUTILUS_PLACED);
    const auto id=g->buildings()[0].id;
    // 工作台没有仓储能力，另以真实私人仓库检查跨玩家访问权限。
    CHECK(g->player_facility(guest,3,id,NAUTILUS_WITHDRAW,1,1)==NAUTILUS_OUT_OF_REACH);
    CHECK(g->player_remove(owner,4,id)==NAUTILUS_REMOVED);
    CHECK(g->player_craft(owner,5,test_buildings::warehouse)==NAUTILUS_CRAFTED);
    CHECK(g->player_build(owner,6,test_buildings::warehouse,0,NAUTILUS_ASSET_PRIVATE)==NAUTILUS_PLACED);
    const auto warehouse=g->buildings()[0].id;
    CHECK(g->player_facility(guest,4,warehouse,NAUTILUS_WITHDRAW,1,1)==NAUTILUS_DENIED);
    CHECK(g->player_remove(owner,7,warehouse)==NAUTILUS_REMOVED);
    const auto before=g->player_view(owner);
    CHECK(g->switch_player_item(guest,5,before->inventory.items.front().id)==NAUTILUS_DENIED);
    CHECK(g->submit_player(guest,6,{},{},0,NAUTILUS_BUY_SEED)==NAUTILUS_OK);
    CHECK(g->submit_player(guest,6,{},{},0,NAUTILUS_BUY_SEED)==NAUTILUS_DENIED);
    g.update(20);
    CHECK(count(*g->player_view(guest),"nautilus_seed")==initial_seeds+1);
    CHECK(g->player_view(guest)->inventory.state.gold<before->inventory.state.gold);
    CHECK(g->player_view(owner)->inventory.state.gold==before->inventory.state.gold);
    // 离开时撤销尚未执行的请求，旧会话不能操作新角色。
    CHECK(g->submit_player(guest,7,{},{},0,NAUTILUS_BUY_SEED)==NAUTILUS_OK);
    const auto saved_guest=g.capture_member(guest);
    CHECK(g.remove_test_player(guest)&&!g->player_view(guest));
    const auto fresh=g.reconnect_test_player(saved_guest.player_id);
    g.update(20);
    CHECK(fresh&&fresh!=guest&&count(*g->player_view(fresh),"nautilus_seed")==initial_seeds+1);
    CHECK(g->submit_player(guest,7,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_DENIED);
    const auto items=g->player_view(fresh)->inventory.items;
    auto tool=std::find_if(items.begin(),items.end(),[](const auto& item){
        return std::string_view(item.definition_id)=="nautilus_tool";
    });
    CHECK(tool!=items.end() && g->switch_player_item(fresh,1,tool->id)==NAUTILUS_OK);
    for(int i=0;i<50;++i)g.update(20);
    const auto switched=g->player_view(fresh);
    CHECK(std::any_of(switched->inventory.items.begin(),switched->inventory.items.end(),[&](const auto& row){
        return row.id==tool->id && row.slot==NAUTILUS_SLOT_MAIN_HAND;
    }));
    CHECK(g.create_test_player(303)&&g.create_test_player(404)&&g.create_test_player(505));

    // 战斗中主人离线，访客仍能命中掠夺者，且离线角色不出现在玩家视图中。
    PlanetGeneration gen;
    gen.actors="- {definition_id: nautilus_raider, x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword], spares: []}\n";
    LocalGame battle(argv[1],42,101,22,1,gen);
    const auto enemy=battle->snapshot().actors.back();
    guest=battle.create_test_player(202);
    battle.update(20);
    CHECK(battle->submit_player(battle->primary_session(),1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(battle->submit_player(guest,1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    battle.update(20);
    CHECK(count(*battle->player_view(guest),"nautilus_wood")==initial_wood+1&&battle->home_state().wood==0);
    CHECK(battle->submit_player(guest,2,{},{},0,NAUTILUS_PRIMARY_ACTION,enemy.id)==NAUTILUS_OK);
    battle.update(20);
    const auto saved_first=battle.capture_member(battle->primary_session());
    CHECK(battle.remove_test_player(battle->primary_session()));
    CHECK(battle->player_view(guest)->visible.size()==battle->snapshot().actors.size());
    bool hit=false;
    for(int i=0;i<100&&!hit;++i){
        CHECK(battle.update(20)==1);
        for(const auto& actor:battle->snapshot().actors)
            if(actor.id==enemy.id&&actor.hp<enemy.hp)hit=true;
    }
    CHECK(hit);
    const auto first=battle->player_view(guest);
    // 以受伤后回满生命判定重生，跨重生保持角色实体身份。
    bool hurt=false;
    for(int i=0;i<1800;++i){
        battle.update(20);
        const auto stats=battle->player_view(guest)->attributes;
        if(stats.health<stats.max_health)hurt=true;
        else if(hurt)break;
    }
    const auto revived=battle->player_view(guest);
    CHECK(hurt&&revived->attributes.health==revived->attributes.max_health&&revived->self==first->self);
    CHECK(revived->inventory.state.gold==first->inventory.state.gold);
    CHECK(count(*revived,"nautilus_wood")==count(*first,"nautilus_wood") && count(*revived,"nautilus_sword")==count(*first,"nautilus_sword"));
    CHECK(battle.remove_test_player(guest)&&!battle->has_players());
    CHECK(battle.reconnect_test_player(saved_first.player_id)&&battle.update(20)==1);
    std::cout<<"共享采集、家园权限、独立钱包、会话重连及离线战斗通过\n";
}
