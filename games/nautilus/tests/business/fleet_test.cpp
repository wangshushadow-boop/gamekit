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
    CHECK(services.create_ship(9,a->address,2,{31}));
    CHECK(!services.board(*a,9,0,3,2)&&services.board(*a,9,0,1,2));
    CHECK(!services.board(*b,9,0,1,2)&&services.board(*b,9,1,1,2));
    CHECK(!host.move_player(*a,{1,12}));
    CHECK(host.organization_action(11,1,0,0)==NAUTILUS_OK);
    CHECK(host.organization_action(12,1,0,0)==NAUTILUS_OK);
    using Term=WorldServices::Term;
    const auto first=*services.membership(11),second=*services.membership(12);
    auto revision=[&]{return services.relation(11,12).revision;};
    CHECK(!services.sign(*a,{11,12,Term::truce,8,revision(),first,second},a));
    CHECK(services.sign(*a,{11,12,Term::truce,8,revision(),first,second},b));
    CHECK(services.sign(*a,{11,12,Term::war,0,revision(),first}));
    const auto pact=services.relation(11,12);
    CHECK(pact.relation!=pact.base&&pact.expires_at==8);
    auto restored=GameHost::restore(argv[1],host.save(),false);
    CHECK(restored->services().ship(9)==services.ship(9));
    CHECK(restored->advance_time(7)&&restored->services().relation(11,12)==pact);
    CHECK(restored->advance_time(8)&&restored->services().relation(11,12).relation==pact.base);
    CHECK(services.disembark(*a,9)&&host.move_player(*a,{1,12}));
}
