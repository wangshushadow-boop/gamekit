#include "../character_checks.hpp"
#include "nautilus/world_services.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<std::endl;std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42)&&host.create_planet({7,42,1,true}));
    CHECK(host.place_planet(7,{1,2000})&&host.define_scene({1,SceneKind::surface,true}));
    for(auto id:{11u,12u}){
        CHECK(host.create_instance(id,1)&&host.mount_instance(id,{1,7}));
        CHECK(host.create_player(id)&&host.create_character(id)&&host.assign_character_owner(id,id));
    }
    const auto a=host.attach_player(11,11,{1,11}),b=host.attach_player(12,12,{1,11});
    CHECK(a&&b);
    auto& services=host.services();
    const InstanceBinding players[]={*a,*b};
    const WorldServices::Target target{7,1,1,11};
    // 单独恢复未完结的争夺，只有实战命中能够改变控制权。
    auto branch=GameHost::restore(argv[1],host.save(),false);
    const auto first=branch->attach_player(11,11,a->address),second=branch->attach_player(12,12,b->address);
    CHECK(first&&second);
    const InstanceBinding rivals[]={*first,*second};
    CHECK(branch->services().open_contest(target,rivals)&&!branch->services().open_contest(target,rivals));
    CHECK(!branch->services().create_party(*first));
    auto resumed=GameHost::restore(argv[1],branch->save(),false);
    const auto pending=resumed->services().contest(7,1);
    CHECK(pending&&pending->target==target&&!pending->winner&&pending->losses.empty());
    CHECK(!host.directory().owner(7));
    CHECK(host.create_planet({8,42,1,false})&&host.place_planet(8,{1,6000})&&host.claim_planet(11,8));
    CHECK(host.create_instance(15,1)&&host.mount_instance(15,{1,8}));
    const auto party=host.move_group(players,{1,15});
    const WorldServices::Target private_site{8,1,1,15};
    CHECK(party&&services.safety(party->at(0),8,true)&&!services.open_contest(private_site,*party));
    CHECK(services.safety(party->at(0),8,false));
    CHECK(!services.contest(8,1)&&host.directory().owner(8)==11);
    CHECK(host.define_scene({2,SceneKind::interior})&&host.create_instance(20,2)&&host.mount_instance(20,{1}));
    CHECK(services.publish_venue({9,business::civilization::city_services::Kind::casino,{1,20},3,1,true}));
    const auto guest=host.move_player(party->at(0),{1,20});
    CHECK(guest&&services.venue(*guest,9)->venue.fee==3);
    const auto before=host.capture_character(11).gold;
    const WorldServices::Visit ticket{9,88,3,1};
    const auto roll=services.visit(*guest,ticket);
    CHECK(roll&&!roll->replayed&&host.disconnect_player(*guest)&&!services.visit(*guest,ticket));
    auto saved=GameHost::restore(argv[1],host.save(),false);
    CHECK(!saved->services().contest(7,1));
    const auto again=saved->attach_player(11,11,{1,20});
    CHECK(again);
    const auto retry=saved->services().visit(*again,ticket);
    CHECK(retry&&retry->replayed&&roll->result==retry->result&&saved->capture_character(11).gold==before-3);
}
