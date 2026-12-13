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
    // 即时采集可能在下一帧之前保存，发现与资产必须同时可见。
    bool committed=false;
    CHECK(host.transact_asset(*a,1,1,"GATHER",asset::Command{asset::Action{NAUTILUS_GATHER_WOOD}},committed)==NAUTILUS_OK);
    CHECK(committed);
    CHECK(host.capture_character(11).collection_mask&NAUTILUS_FOUND_WOOD);
    CHECK(services.discovery(1));
    CHECK(services.discovery(1)->character==11);
    CHECK(services.survey(*a,NAUTILUS_FOUND_WOOD));
    for(auto id:{8u,9u,10u}){
        CHECK(host.create_planet({id,id,1,false}));
        CHECK(host.place_planet(id,{1,int64_t(id)*2000}));
    }
    CHECK(host.claim_planet(11,8)&&host.claim_planet(12,9));
    const auto first=services.planet_quote(*a,10),second=services.planet_quote(*b,10);
    CHECK(first&&second);
    const auto before=host.capture_character(11).gold,other=host.capture_character(12).gold;
    auto altered=*first;
    --altered.amount;
    CHECK(!services.buy_planet(*a,1,altered));
    CHECK(services.buy_planet(*a,1,*first)&&!services.buy_planet(*b,2,*second));
    CHECK(services.buy_planet(*a,1,*first)&&!services.buy_planet(*a,1,altered));
    CHECK(host.directory().home(11)==8&&host.directory().owner(8)==11&&host.directory().owner(10)==11);
    CHECK(host.capture_character(11).gold==before-first->amount&&host.capture_character(12).gold==other);
    using Action=WorldServices::Action;
    CHECK(services.access(11,9,Action::attack).allowed&&services.access(12,10,Action::attack).allowed);
    CHECK(!services.safety(*a,10,true,true)&&services.safety(*a,10,true,false));
    CHECK(!services.access(11,9,Action::attack).allowed&&!services.access(12,10,Action::attack).allowed);
    CHECK(services.access(12,8,Action::attack).allowed);
    auto next=GameHost::restore(argv[1],host.save(),false);
    CHECK(!next->services().access(11,9,Action::attack).allowed);
    const auto rejoined=next->attach_player(11,11,a->address);
    CHECK(rejoined&&next->services().buy_planet(*rejoined,1,*first));
    CHECK(next->capture_character(11).gold==before-first->amount);
    CHECK(next->abandon_planet(11,10)&&next->services().access(11,9,Action::attack).allowed);
}
