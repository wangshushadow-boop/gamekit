#include "../character_checks.hpp"
#include "nautilus/world_services.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<std::endl;std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const auto generated=GameHost::create_local(argv[1],42,11,7,1);
    const auto start=generated->directory().placements().at(7);
    const auto galaxy=generated->directory().universes().at(start.universe_id).galaxy;
    CHECK(start.x>galaxy.x);
    CHECK(generated->services().encounters({11,7,1,0,{start.universe_id,start.x+100}}).empty());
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
    auto build=[&](uint32_t kind,uint32_t cell){
        const auto draft=services.plan_build(*a,130,kind,{cell},cell+1);
        CHECK(draft);
        CHECK(services.build(*a,*draft));
        return draft->building.id;
    };
    const auto home=build(2,0),store=build(3,2),farm=build(4,4),plant=build(7,48);
    CHECK(services.move_in(*a,100,home));
    CHECK(services.start_shift(*a,1,{{100,farm}}));
    CHECK(services.connect(*a,0,{{plant,store,true,false,0},{store,farm,true,false,4}}));
    CHECK(services.power_grid(*a,1,plant,{{farm,{5,0,2},1,store}}));

    CHECK(host.create_planet({9,42,1,false})&&host.place_planet(9,{1,-5000}));
    CHECK(host.create_instance(14,1)&&host.mount_instance(14,{1,9})&&host.select_local_view(11));
    const auto engine=build(6,6);
    CHECK(services.connect(*a,1,{{plant,engine,true,false,0}}));
    CHECK(services.power_grid(*a,2,plant,{{engine,{2,0,0},1,0}}));
    WorldServices::EngineeringRequest move{11,7,engine,0,{1,4000}};
    CHECK(!services.preview_engineering(*b,move));
    CHECK(!services.preview_engineering(*a,{11,7,farm,0,{1,4000}}));
    const auto route=services.preview_engineering(*a,move);
    CHECK(route);
    const auto project=services.start_engineering(*a,*route);
    CHECK(project&&services.pause_engineering(*a,project->id,true));
    CHECK(!services.advance_engineering(project->id)&&!host.abandon_planet(11,7));
    CHECK(host.travel(9,NAUTILUS_RELOCATE)==NAUTILUS_DENIED&&host.local_surface().planet_id()==7);
    CHECK(services.pause_engineering(*a,project->id,false));
    CHECK(services.advance_engineering(project->id)&&!services.advance_engineering(project->id));
    CHECK(host.directory().placements().at(7).x==4000&&host.directory().home(11)==7);
    CHECK(host.create_planet({8,42,1,false})&&host.place_planet(8,{1,6000}));
    const auto quote=services.planet_quote(*a,8);
    CHECK(quote&&services.buy_planet(*a,70,*quote));
    CHECK(host.create_instance(13,1)&&host.mount_instance(13,{1,8}));
    const auto away=host.move_player(*a,{1,13});
    CHECK(away);
    const auto destination=host.destination(1,host.directory().home(11),0,11);
    CHECK(destination&&*destination==a->address);
    const auto back=host.move_player(*away,*destination);
    CHECK(back&&services.building(home));
    WorldServices::EngineeringRequest merge{11,7,engine,8,{1,6000}};
    CHECK(services.power_grid(*back,3,plant,{{engine,{2,0,0},1,0}}));
    const auto before=host.save();
    CHECK(services.preview_engineering(*back,merge)&&before==host.save());
    CHECK(host.unmount_instance(13)&&host.destroy_instance(13)&&host.set_home(11,8));
    CHECK(host.create_instance(15,1)&&host.mount_instance(15,{1,8}));
    CHECK(services.delegate(*back,8,12,WorldServices::Action::build,true));
    CHECK(!services.preview_engineering(*back,merge));
    CHECK(services.delegate(*back,8,12,WorldServices::Action::build,false));
    const auto proposal=services.preview_engineering(*back,merge);
    CHECK(proposal);
    const auto join=services.start_engineering(*back,*proposal);
    CHECK(join&&join->relocations.size()==2);
    CHECK(services.safety(*back,8,true));
    const auto protected_save=host.save();
    CHECK(!services.advance_engineering(join->id)&&protected_save==host.save());
    CHECK(services.safety(*back,8,false));
    const auto loaded=GameHost::restore(argv[1],host.save(),false);
    CHECK(loaded->services().advance_engineering(join->id));
    const auto done=GameHost::restore(argv[1],loaded->save(),false);
    CHECK(done->directory().home(11)==7&&!done->directory().planets().contains(8));
    CHECK(done->directory().placements().at(7).x==6000&&done->services().building(home));
    CHECK(!done->directory().instances().contains(15)&&done->directory().instances().contains(11));
    CHECK(done->services().engineering(join->id)->complete);
}
