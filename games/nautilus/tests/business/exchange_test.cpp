#include "../character_checks.hpp"
#include "nautilus/world_services.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<std::endl;std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42)&&host.create_planet({7,42,1,false}));
    CHECK(host.place_planet(7,{1,2000})&&host.define_scene({1,SceneKind::surface,true}));
    for(auto id:{11u,12u}){
        if(id==11)CHECK(host.create_instance(id,1)&&host.mount_instance(id,{1,7}));
        CHECK(host.create_player(id)&&host.create_character(id)&&host.assign_character_owner(id,id));
    }
    const auto a=host.attach_player(11,11,{1,11}),b=host.attach_player(12,12,{1,11});
    CHECK(a&&b);
    auto& services=host.services();
    CHECK(host.claim_planet(11,7));
    CHECK(host.advance_time(1));
    bool committed=false;
    CHECK(host.transact_asset(*a,1,1,"wood",asset::Command{asset::Action{NAUTILUS_GATHER_WOOD}},committed)==NAUTILUS_OK);
    const auto sample=services.survey(*a,NAUTILUS_FOUND_WOOD);
    CHECK(sample&&services.start_research(*a,1,{{1,1,{}}}));
    CHECK(services.research(*a,1,20,1,sample->fact_id,1));
    CHECK(!services.research(*a,1,20,1,sample->fact_id,1)&&services.unlocked(1,1,11));
    CHECK(services.license(*a,1,1,12,true)&&services.unlocked(1,1,12));
    auto count=[](const CharacterData& data){
        uint32_t result=0;
        for(const auto& s:data.stacks)if(s.definition_id=="nautilus_wood")result+=s.quantity;
        return result;
    };
    const auto alice=host.capture_character(11),bob=host.capture_character(12);
    CHECK(host.grant_item(*b,"nautilus_wood",4));
    WorldServices::Terms terms{10,11,12,"nautilus_wood",4,3,5,7,1,21};
    auto gear=terms;
    gear.item="nautilus_tool";
    CHECK(!services.trade(*a,*b,gear));
    CHECK(services.trade(*a,*b,terms)&&services.trade(*a,*b,terms));
    CHECK(host.capture_character(11).gold==alice.gold-12);
    CHECK(services.fulfill(*a,*b,10,11,2,7));
    CHECK(host.capture_character(12).gold==bob.gold+6);
    auto next=GameHost::restore(argv[1],host.save(),false);
    const auto x=next->attach_player(11,11,a->address),y=next->attach_player(12,12,b->address);
    auto& market=next->services();
    CHECK(x&&y&&market.fulfill(*x,*y,10,11,2,7));
    CHECK(!market.fulfill(*x,*y,10,11,1,7)&&market.order(10)->remaining==2);
    CHECK(market.fulfill(*x,*y,10,12,2,7)&&market.order(10)->remaining==0);
    CHECK(count(next->capture_character(11))==count(alice)+4&&count(next->capture_character(12))==count(bob));
    CHECK(next->capture_character(11).gold==alice.gold-12&&next->capture_character(12).gold==bob.gold+12);
    CHECK(market.unlocked(1,1,12)&&!market.research(*x,1,20,1,sample->fact_id,1));
    CHECK(count(next->capture_character(11))==count(alice)+4);
}
