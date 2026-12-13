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
    CHECK(host.grant_item(*a,"nautilus_wood",20)&&host.grant_item(*a,"nautilus_stone",15));
    auto build=[&](uint32_t kind,uint32_t cell){
        const auto draft=services.plan_build(*a,130,kind,{cell},cell+1);
        CHECK(draft);
        CHECK(services.build(*a,*draft));
        return draft->building.id;
    };
    const auto home=build(2,0),store=build(3,2),farm=build(4,4);
    CHECK(services.move_in(*a,100,home));
    CHECK(services.employ(*a,1,{{100,farm}},1,true));
    CHECK(services.connect(*a,0,{{store,farm,true,false,4}}));
    CHECK(services.distribute(*a,1,{{store,10,0}},{{farm,{5,0,2},1,store}}));
    CHECK(!services.employ(*a,1,{{100,store}},1,true));
    CHECK(services.settlement(7)->assignments.front().facility==farm);
    CHECK(services.supply(farm)->available.energy==5);
    const auto cargo=services.dispatch(*a,farm,1,2);
    CHECK(cargo&&!services.connect(*b,1,{}));
    CHECK(services.connect(*a,1,{}));
    CHECK(host.advance_time(cargo->arrival_tick)&&!services.arrive(cargo->id));
    CHECK(host.create_planet({8,42,1,true})&&host.place_planet(8,{1,5000}));
    CHECK(host.create_instance(21,1)&&host.mount_instance(21,{1,8}));
    CHECK(services.create_party(*a)&&services.create_party(*b));
    const auto event=services.schedule_event({1,1,42,0,50,2});
    CHECK(event&&event->planet==8);
    auto first=host.move_player(*a,{1,21}),second=host.move_player(*b,{1,21});
    CHECK(first&&second);
    using K=WorldServices::Contribution;
    CHECK(services.contribute(*first,1,1,101,K::combat,3));
    // 贡献归玩家所有，不能靠换队再次上报同一次事实。
    CHECK(services.leave_party(*first)&&services.invite_member(*second,11)&&services.join_party(*first,12));
    CHECK(!services.contribute(*first,1,1,101,K::combat,3));
    CHECK(services.contribute(*second,1,1,102,K::healing,2));
    CHECK(services.finish_event(1,1,WorldServices::Outcome::defeated));
    CHECK(!services.finish_event(1,1,WorldServices::Outcome::escaped));
    CHECK(services.winners(1,1).size()==2);
    auto saved=GameHost::restore(argv[1],host.save(),false);
    CHECK(saved->services().settlement(7)==services.settlement(7));
    CHECK(saved->services().winners(1,1)==services.winners(1,1));
    CHECK(!saved->services().arrive(cargo->id));
    auto owner=saved->attach_player(11,11,first->address);
    CHECK(owner);
    auto homecoming=saved->move_player(*owner,{1,11});
    CHECK(homecoming&&saved->services().connect(*homecoming,2,{{store,farm,true,false,4}}));
    CHECK(!saved->services().arrive(cargo->id));
    CHECK(saved->advance_time(cargo->arrival_tick+1)&&saved->services().arrive(cargo->id));
    CHECK(!saved->services().arrive(cargo->id));
}
