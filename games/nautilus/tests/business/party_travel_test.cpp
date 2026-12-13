#include "../character_checks.hpp"
#include "nautilus/world_services.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<std::endl;std::exit(1);}}while(false)
using namespace nautilus;
#include <algorithm>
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
    using Contact=WorldServices::Contact;
    CHECK(services.contact(*a,12,Contact::request)&&services.contact(*b,11,Contact::accept));
    CHECK(services.create_party(*a));
    const auto prior=services.membership(11)->revision;
    CHECK(!services.join_party(*b,11)&&services.invite_member(*a,12)&&services.join_party(*b,11));
    CHECK(!services.travel_party(*a,prior,{1,12}));
    const auto revision=services.membership(11)->revision;
    const auto initial=host.capture_character(11);
    const auto helmet=std::ranges::find(initial.stacks,"nautilus_helmet",&SavedStack::definition_id);
    CHECK(helmet!=initial.stacks.end());
    auto equip=[&](uint64_t serial,uint32_t slot){
        bool committed=false;
        const auto id=helmet->item_id;
        const auto result=host.transact_asset(*a,serial,serial,"E "+std::to_string(id)+" "+std::to_string(slot),
                                             asset::Command{asset::Equip{id,slot}},committed);
        CHECK(committed);
        return result;
    };
    CHECK(equip(1,NAUTILUS_SLOT_MAIN_HAND)!=NAUTILUS_OK);
    test::same_assets(initial,host.capture_character(11));
    CHECK(equip(2,NAUTILUS_SLOT_HEAD)==NAUTILUS_OK);
    const auto equipped=host.capture_character(11);
    CHECK(!equipped.equipped.empty()&&test::instances(equipped)==test::instances(initial));
    CHECK(!services.travel_party(*b,revision,{1,12}));
    const auto moved=services.travel_party(*a,revision,{1,12});
    CHECK(moved&&moved->size()==2&&!services.leave_party(*b));
    for(auto player:{11u,12u}){
        CHECK(host.online_players().at(player).address.instance_id==12);
        CHECK(services.membership(player)->party==11);
    }
    auto restored=GameHost::restore(argv[1],host.save(),false);
    test::same_assets(equipped,restored->capture_character(11));
    CHECK(restored->services().membership(12)->party==11);
    CHECK(restored->services().membership(11)->revision==revision);
    CHECK(services.leave_party(host.online_players().at(12)));
    CHECK(!services.membership(12)->party);
    CHECK(services.contact(host.online_players().at(12),11,Contact::block));
    CHECK(!services.invite_member(host.online_players().at(11),12));
    CHECK(host.organization_action(11,1,0,0)==NAUTILUS_OK);
    CHECK(host.organization_action(11,2,12,0)==NAUTILUS_DENIED);
}
