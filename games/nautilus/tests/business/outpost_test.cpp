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
    CHECK(host.grant_item(*a,"nautilus_wood",1));
    const auto bench=services.plan_build(*a,130,1,{0},1);
    CHECK(bench&&!services.build(*b,*bench));
    WorldServices::Edits pit;
    pit.terrain={{{0,0,1,1},-100}};
    pit.accept_downstream=true;
    auto earlier=services.preview(*a,130,pit);
    CHECK(earlier&&services.build(*a,*bench)&&!services.build(*a,*bench));
    CHECK(!services.terraform(*a,*earlier)&&!services.preview(*a,130,pit));
    CHECK(services.building(bench->building.id)==bench->building);
    CHECK(host.advance_time(10));
    CHECK(services.create_party(*a)&&services.create_party(*b));
    const InstanceBinding rivals[]={*b,*a};
    CHECK(services.open_contest({7,1,100,11},rivals));
    const auto initial=services.incident(services.contest(7,1)->response_id);
    CHECK(initial&&initial->first_invasion_tick==10&&initial->arrival>10);
    CHECK(!services.safety(*a,7,true)&&!host.abandon_planet(11,7));
    CHECK(host.advance_time(11)&&!services.open_contest({7,1,100,11},rivals));
    CHECK(services.incident(initial->response_id)==initial);
    CHECK(host.define_scene({2,SceneKind::dungeon,true}));
    CHECK(host.define_scene({3,SceneKind::interior})&&host.create_instance(20,3)&&host.mount_instance(20,{1}));
    CHECK(services.publish_venue({3,business::civilization::city_services::Kind::quests,{1,20},0,1,true}));
    // 私星战局不能靠旅行脱身。另两队进入独立副本，原警情随同一个世界保存。
    CHECK(!host.move_player(*a,{1,20})&&!host.move_player(*b,{1,20}));
    for(auto player:{13u,14u}){
        CHECK(host.create_player(player)&&host.create_character(player)&&host.assign_character_owner(player,player));
        const auto visitor=host.attach_player(player,player,{1,20});
        CHECK(visitor&&services.create_party(*visitor));
        const uint64_t id=player+10;
        CHECK(host.create_instance(id,2)&&host.mount_instance(id,{1}));
        CHECK(services.accept_challenge(*visitor,3,{1,id}));
        CHECK(services.travel_party(*visitor,services.membership(player)->revision,{1,id}));
    }
    const auto one=host.online_players().at(13),two=host.online_players().at(14);
    const auto run=services.enter_challenge(one),other=services.enter_challenge(two);
    CHECK(run&&other);
    CHECK(host.dispatch_input(one,1,input::Move{{run->target==1?-1.:1.,0,0},{},0,0,0,1,true})==NAUTILUS_OK);
    for(int i=0;i<15;++i)CHECK(host.update(20)==1);
    CHECK(services.interact_challenge(one,run->generation,run->target));
    CHECK(!services.interact_challenge(one,run->generation,run->target));
    CHECK(services.enter_challenge(two)==other);
    auto next=GameHost::restore(argv[1],host.save(),false);
    const auto back=next->attach_player(13,13,one.address);
    CHECK(back&&next->services().enter_challenge(*back)->cleared==1);
    CHECK(next->services().building(bench->building.id)==bench->building);
    CHECK(next->advance_time(initial->arrival-1)&&next->services().reinforcements().empty());
    CHECK(next->advance_time(initial->arrival)&&next->services().reinforcements().size()==1);
}
