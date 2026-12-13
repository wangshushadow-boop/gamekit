#include "building_ids.hpp"
#include "local_game.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace nautilus;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void step(LocalGame& g,int n){while(n--)g.update(20);}
auto player(LocalGame& g){
    std::vector<nautilus_actor_combat_frame> rows(g->combat_actor_count());
    g->read_combat_actors(rows);
    return rows.front();
}
void walk(LocalGame& g,Vec3 direction,int ticks){
    check(g->submit_input(1,0,0,0)==0,"walk input");
    g->set_motion(direction,direction,0);
    step(g,ticks);
    check(g->submit_input(0,0,0,0)==0,"stop input");
}
void jump(LocalGame& g){
    step(g,30);
    const auto start=player(g);
    check(start.height_m==0,"feet must be supported before jumping");
    check(g->submit_input(0,0,0,NAUTILUS_JUMP)==0,"jump input");
    double rise=0;
    const auto up=g.capture_player().p;
    for(int i=0;i<90;++i){
        step(g,1);
        const auto row=player(g);
        rise=std::max(rise,dot(sub(row.world_origin,start.world_origin),up));
    }
    const auto end=player(g);
    std::cout<<"radial jump "<<rise<<" m, landing error "<<dot(sub(end.world_origin,start.world_origin),up)<<" m\n";
    check(rise>.15&&end.height_m==0&&std::abs(dot(sub(end.world_origin,start.world_origin),up))<.035,"radial jump and landing");
}
}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    LocalGame g(argv[1],42);
    g.enable_planet_physics();
    step(g,15);
    auto guest=g.create_test_player(2);
    check(guest!=0,"guest join");
    step(g,2);
    std::vector<nautilus_actor_combat_frame> actors(g->combat_actor_count());
    g->read_combat_actors(actors);
    const auto peer=g->player_view(guest)->self;
    auto other=std::find_if(actors.begin(),actors.end(),[peer](const auto& a){return a.id==peer;});
    check(other!=actors.end()&&other->height_m==0&&actors.front().height_m==0,"both players spawn grounded");
    auto separation=sub(other->world_origin,actors.front().world_origin);
    check(dot(separation,separation)>.64*.64,"player spawn capsules overlap");
    check(g.remove_test_player(guest),"guest leave");
    walk(g,{1,0,0},50);
    double x=player(g).world_origin.x;
    std::cout<<"fence contact x "<<x<<" m\n";
    check(x>.25&&x<.65,"yard fence should block walking");
    const auto saved=g->capture_planet(1);
    auto state=g.capture_player();
    LocalGame home(argv[1],42);
    home.enable_planet_physics();
    home.grant_starter_items();
    check(home->place_building(test_buildings::bench,0)==NAUTILUS_PLACED,"place bench");
    walk(home,{0,0,-1},60);
    check(player(home).world_origin.z > -2.2,"placed bench must block walking");
    check(home->remove_building(home->buildings().front().id)==NAUTILUS_REMOVED,"remove bench");
    walk(home,{0,0,-1},130);
    auto deck=player(home);
    std::cout<<"home foot "<<deck.world_origin.y<<", "<<deck.world_origin.z<<"\n";
    check(deck.world_origin.z < -4 &&deck.world_origin.z > -8.4,"enter home over steps");
    check(deck.world_origin.y>home->snapshot_header().radius+.3,"standing on raised floor");
    jump(home);
    // 南半球非极点、非格点的位置，重力、离地和落地均沿当地径向。
    state.p={.6,-.8,0};state.f={0,0,1};
    LocalGame south(argv[1],42);
    check(south.restore_player_and_planet(state,saved),"move to southern hemisphere");
    south.enable_planet_physics();
    jump(south);
}
