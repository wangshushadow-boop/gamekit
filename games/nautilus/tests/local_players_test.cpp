#include "nautilus/universe.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";std::exit(1);}}while(false)
using namespace nautilus;

static uint32_t count(const Game::LocalView& view,std::string_view key){
    uint32_t total=0;
    for(const auto& item:view.inventory.items)if(item.definition_id==key)total+=item.quantity;
    return total;
}

int main(int argc,char** argv){
    CHECK(argc==2);
    Universe universe(argv[1],42,101,22,NAUTILUS_FOREST,true);
    auto& g=universe.game();
    auto owner=g.primary_session(),guest=g.join_player(202);
    CHECK(owner&&guest&&guest!=owner&&!g.join_player(0)&&!g.join_player(202));
    CHECK(g.player_view(owner)->self!=g.player_view(guest)->self);
    const auto initial=*g.player_view(owner);
    const auto initial_wood=count(initial,"nautilus_wood"),initial_seeds=count(initial,"nautilus_seed");
    CHECK(count(*g.player_view(guest),"nautilus_wood")==initial_wood);
    CHECK(g.submit_player(guest,1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(g.submit_player(owner,1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(g.update(20)==1);
    CHECK(count(*g.player_view(owner),"nautilus_wood")+count(*g.player_view(guest),"nautilus_wood")==2*initial_wood+1);
    CHECK(g.player_craft(owner,2,NAUTILUS_BENCH)==NAUTILUS_CRAFTED);
    CHECK(g.player_build(owner,3,NAUTILUS_BENCH,0)==NAUTILUS_PLACED);
    const auto id=g.buildings()[0].id;
    CHECK(g.player_remove(guest,2,id)==NAUTILUS_OWNERSHIP_REQUIRED);
    CHECK(g.player_facility(guest,3,id,NAUTILUS_WITHDRAW,1,1)==NAUTILUS_DENIED);
    CHECK(g.submit_player(guest,4,{},{},0,NAUTILUS_REMOVE_BUILDING)==NAUTILUS_OK);
    g.update(20);
    CHECK(g.buildings().size()==1);
    CHECK(g.player_remove(owner,4,id)==NAUTILUS_REMOVED);
    const auto before=g.player_view(owner);
    CHECK(g.switch_player_item(guest,5,before->inventory.items.front().id)==NAUTILUS_DENIED);
    CHECK(g.submit_player(guest,6,{},{},0,NAUTILUS_BUY_SEED)==NAUTILUS_OK);
    CHECK(g.submit_player(guest,6,{},{},0,NAUTILUS_BUY_SEED)==NAUTILUS_DENIED);
    g.update(20);
    CHECK(count(*g.player_view(guest),"nautilus_seed")==initial_seeds+1);
    CHECK(g.player_view(guest)->inventory.state.gold<before->inventory.state.gold);
    CHECK(g.player_view(owner)->inventory.state.gold==before->inventory.state.gold);
    // 离开时撤销尚未执行的请求，旧会话不能操作新角色。
    CHECK(g.submit_player(guest,7,{},{},0,NAUTILUS_BUY_SEED)==NAUTILUS_OK);
    CHECK(g.leave_player(guest)&&!g.player_view(guest));
    const auto fresh=g.join_player(202);
    g.update(20);
    CHECK(fresh&&fresh!=guest&&count(*g.player_view(fresh),"nautilus_seed")==initial_seeds+1);
    CHECK(g.submit_player(guest,7,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_DENIED);
    const auto items=g.player_view(fresh)->inventory.items;
    auto tool=std::find_if(items.begin(),items.end(),[](const auto& item){
        return std::string_view(item.definition_id)=="nautilus_tool";
    });
    CHECK(tool!=items.end() && g.switch_player_item(fresh,1,tool->id)==NAUTILUS_OK);
    for(int i=0;i<50;++i)g.update(20);
    const auto switched=g.player_view(fresh);
    CHECK(std::any_of(switched->inventory.items.begin(),switched->inventory.items.end(),[&](const auto& row){
        return row.id==tool->id && row.slot==NAUTILUS_SLOT_MAIN_HAND;
    }));
    CHECK(g.join_player(303)&&g.join_player(404)&&g.join_player(505));
    bool refused=false;
    try{universe.save();}catch(const std::logic_error&){refused=true;}
    CHECK(refused);
    CHECK(universe.travel(22,NAUTILUS_ABANDON)==NAUTILUS_DENIED);

    // 战斗中主人离线，访客仍能命中掠夺者，且离线角色不出现在玩家视图中。
    PlanetGeneration gen;
    gen.actors="schema_version: 1\nactors:\n  - {x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword], spares: []}\n";
    Game battle(argv[1],42,101,22,NAUTILUS_FOREST,gen);
    const auto enemy=battle.snapshot().actors.back();
    guest=battle.join_player(202);
    battle.update(20);
    CHECK(battle.submit_player(battle.primary_session(),1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(battle.submit_player(guest,1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    battle.update(20);
    CHECK(count(*battle.player_view(guest),"nautilus_wood")==initial_wood+1&&battle.home_state().wood==0);
    CHECK(battle.submit_player(guest,2,{},{},0,NAUTILUS_PRIMARY_ACTION,enemy.id)==NAUTILUS_OK);
    battle.update(20);
    CHECK(battle.leave_player(battle.primary_session()));
    CHECK(battle.player_view(guest)->visible.size()+1==battle.snapshot().actors.size());
    bool hit=false;
    for(int i=0;i<100&&!hit;++i){
        CHECK(battle.update(20)==1);
        for(const auto& actor:battle.snapshot().actors)
            if(actor.id==enemy.id&&actor.hp<enemy.hp)hit=true;
    }
    CHECK(hit);
    const auto first=battle.player_view(guest);
    for(int i=0;i<1800 && battle.player_view(guest)->self==first->self;++i)battle.update(20);
    const auto revived=battle.player_view(guest);
    CHECK(revived->self!=first->self);
    CHECK(revived->inventory.state.gold==first->inventory.state.gold);
    CHECK(count(*revived,"nautilus_wood")==count(*first,"nautilus_wood") && count(*revived,"nautilus_sword")==count(*first,"nautilus_sword"));
    CHECK(battle.leave_player(guest)&&battle.update(20)==0);
    CHECK(battle.join_player(101)&&battle.update(20)==1);
    std::cout<<"共享采集、家园权限、独立钱包、会话重连及离线战斗通过\n";
}
