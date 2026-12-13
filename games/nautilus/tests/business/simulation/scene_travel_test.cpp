#include "../../character_checks.hpp"
#include <array>
#include <cstdlib>
#include <iostream>

using namespace nautilus;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    auto documents=load_documents(root);
    documents.update("activities.instance.line_capacity","2");
    ConfigScope scope(root,documents);
    GameHost host(root);
    const InstanceAddress first{1,11},second{1,22};
    CHECK(host.create_universe(1,42)&&host.create_planet({7,42,1,true})&&host.place_planet(7,{1}));
    CHECK(host.define_scene({10,SceneKind::surface,true}));
    for(const auto address:{second,first}){
        CHECK(host.create_instance(address.instance_id,10)&&host.mount_instance(address.instance_id,{1,7}));
    }
    CHECK(host.destination(1,7,0,0)==first);
    for(auto player:{1u,2u,3u,4u}){
        CHECK(host.create_player(player)&&host.create_character(player+10));
        CHECK(host.assign_character_owner(player,player+10));
    }
    CHECK(host.activate_instance(second));
    host.start_host(root,nullptr,nullptr,1);
    CHECK(host.schedule_host()==1&&host.instance_busy(22));
    const auto a=host.attach_player(1,11,first),b=host.attach_player(2,12,first);
    CHECK(a&&b&&host.select_local_view(2));
    const std::array members{*a,*b};
    CHECK(!host.move_group(members,second)&&host.online_players().size()==2);
    CHECK(host.collect_host(true).size()==1);
    const auto resident=host.attach_player(3,13,second);
    CHECK(resident);
    const auto before=host.online_players();
    CHECK(host.destination(1,7,0,0)==second&&host.destination(1,7,0,1)==first);
    CHECK(!host.destination(1,0,11,3)&&host.destination(1,0,11,1)==first);
    CHECK(!host.attach_player(4,14,first));
    CHECK(!host.move_group(members,second)&&host.online_players()==before); // 仅剩一个位置
    CHECK(host.move_group(members,first).value()==std::vector<InstanceBinding>({*a,*b}));
    CHECK(host.disconnect_player(*resident));
    auto invalid=members;
    ++invalid[1].generation;
    CHECK(!host.move_group(invalid,second));
    CHECK(!host.move_group(std::array{*a,*a},second)&&!host.move_group({},second));
    CHECK(host.move_player(*a,first)==a&&host.move_player(*b,first)==b);
    const auto traveler=host.capture_character(11),peer=host.capture_character(12);
    const auto moved=host.move_group(members,second);
    CHECK(moved&&moved->size()==2);
    CHECK(&host.local_surface()==&host.surface_scene(22));
    for(size_t i=0;i<members.size();++i){
        const auto& old=members[i];
        const auto& next=moved->at(i);
        CHECK(next.player_id==old.player_id&&next.character_id==old.character_id&&next.address==second);
        CHECK(next.generation>old.generation&&host.online_players().at(old.player_id)==next);
        CHECK(!host.disconnect_player(old)&&!host.post_motion(old,1,input::Move{}));
        const auto id=host.character_entity(old.character_id);
        CHECK(host.entity(id)->instance_id==22&&host.instance_view(22).cells().find(id));
    }
    CHECK(!host.move_group(members,second)&&!host.move_group(members,first));
    CHECK(host.move_player(moved->front(),first));
    CHECK(!host.move_group(std::array{host.online_players().at(1),moved->back()},first));
    CHECK(host.character_location(11)->address==first&&host.character_location(12)->address==second);
    test::same_assets(traveler,host.capture_character(11));
    test::same_assets(peer,host.capture_character(12));
}
