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
    CHECK(host.create_planet({8,42,1,true})&&host.place_planet(8,{1,5000}));
    for(auto id:{11u,12u}){
        CHECK(host.create_instance(id,1)&&host.mount_instance(id,{1,id==11?7u:8u}));
        CHECK(host.create_player(id)&&host.create_character(id)&&host.assign_character_owner(id,id));
    }
    const auto a=host.attach_player(11,11,{1,11}),b=host.attach_player(12,12,{1,11});
    CHECK(a&&b);
    auto& services=host.services();
    CHECK(host.claim_planet(11,7));
    CHECK(services.accept_survey(*a,1,1,{"nautilus_stone",2}));
    bool committed=false;
    auto gather=[&]{return host.transact_asset(*a,1,1,"wood",asset::Command{asset::Action{NAUTILUS_GATHER_WOOD}},committed);};
    CHECK(gather()==NAUTILUS_OK&&committed&&gather()==NAUTILUS_OK&&!committed);
    CHECK(services.quest(11,1)->progress==1&&services.claim_survey(*a,1)&&!services.claim_survey(*a,1));
    CHECK(host.activate_instance({1,12}));
    const auto physics=host.enable_native_physics();
    CHECK(physics==NAUTILUS_OK||physics==NAUTILUS_DENIED);
    const auto baseline=host.surface_scene(11).physics_scene_revision();
    WorldServices::Edits changes;
    changes.terrain={{{0,0,1,1},100}};
    changes.accept_downstream=true;
    auto plan=services.preview(*a,130,changes);
    CHECK(plan&&plan->materials==1&&!services.terraform(*b,*plan)&&services.terraform(*a,*plan));
    CHECK(host.surface_scene(11).physics_scene_revision()>baseline);
    const auto after=host.capture_character(11);
    CHECK(!services.terraform(*a,*plan));
    test::same_assets(after,host.capture_character(11));
    CHECK(host.surface_scene(11).terrain()[129].height_m==1);
    CHECK(host.surface_scene(12).terrain()[129].height_m==0);
    CHECK(services.create_ship(1,a->address,2,{20,21}));
    CHECK(services.board(*a,1,0,1,2)&&services.board(*b,1,1,1,2));
    CHECK(services.set_route(1,a->address,{1,12},2,0));
    const auto trip=services.voyage(*a,1,{1,12},1);
    CHECK(trip&&!services.sail(*a,*trip,1,2)&&services.ship(1)==trip->ship);
    CHECK(host.disconnect_player(*b)&&!services.sail(*a,*trip,2,2));
    CHECK(host.online_players().at(11)==*a&&services.ship(1)==trip->ship);
    test::same_assets(after,host.capture_character(11));
    CHECK(host.attach_player(12,12,a->address)&&services.sail(*a,*trip,2,2));
    CHECK(!services.sail(*a,*trip,2,2)&&host.capture_character(11).gold==after.gold-2);
    auto restored=GameHost::restore(argv[1],host.save(),false);
    for(auto id:{11u,12u})CHECK(restored->character_location(id)->address==trip->destination);
    CHECK(restored->services().quest(11,1)->claimed&&restored->services().ship(1)->cargo==trip->ship.cargo);
    CHECK(restored->services().ship(1)->address==trip->destination);
    CHECK(restored->activate_instance({1,11})&&restored->surface_scene(11).terrain()[129].height_m==1);
}
