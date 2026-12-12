#include "nautilus/game_host.hpp"
#include <yaml-cpp/yaml.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost world(argv[1]);
    CHECK(world.create_universe(1,42));
    CHECK(!world.create_instance(1,999));
    CHECK(world.define_scene({10,SceneKind::surface,true}));
    CHECK(!world.define_scene({10,SceneKind::interior}));
    CHECK(world.create_planet({7,42,NAUTILUS_FOREST})&&world.place_planet(7,{1}));
    CHECK(world.create_instance(100,10)&&world.mount_instance(100,{1,7}));
    CHECK(world.create_instance(101,10)&&!world.mount_instance(101,{1,7}));
    CHECK(world.destroy_instance(101)&&!world.remove_definition(10));
    CHECK(world.define_scene({20,SceneKind::space}));
    CHECK(world.create_instance(200,20)&&!world.create_instance(201,20));
    CHECK(world.mount_instance(200,{1}));
    CHECK(world.define_scene({30,SceneKind::interior})&&world.create_instance(300,30));
    CHECK(world.mount_instance(300,{1,7}));
    CHECK(world.define_scene({40,SceneKind::dungeon,true}));
    for(auto id:{400u,401u}){
        CHECK(world.create_instance(id,40)&&world.mount_instance(id,{1}));
        CHECK(!world.create_instance(id,40));
    }
    CHECK(!world.remove_definition(40));
    CHECK(world.set_spawn(1,200));
    const auto guest=world.connect_player(std::string(64,'a'));
    CHECK(guest&&guest->address.instance_id==200);
    CHECK(!world.post_motion(*guest,1,input::Aim{}));
    world.disconnect_player(guest->player_id);
    CHECK(world.create_player(10)&&world.create_character(2,nullptr,false)&&world.assign_character_owner(10,2));
    CHECK(!world.place_character(2,{1,200},SurfacePose{}));
    CHECK(!world.place_character(2,{1,100},CartesianPose{}));
    CHECK(world.place_character(2,{1,200},CartesianPose{{5,2,3}}));
    const auto start=world.control_character(10,2);
    CHECK(start);
    CHECK(world.post_motion(*start,1,input::Move{{1,0,0},{},0,0,0,1,true}));
    CHECK(world.update(20)==1);
    auto pose=std::get<CartesianPose>(world.character_location(2)->placement);
    CHECK(pose.position.x>5&&pose.position.y==2);
    auto restored=GameHost::restore(argv[1],world.save());
    CHECK(std::get<CartesianPose>(restored->character_location(2)->placement).position.x==pose.position.x);
    CHECK(restored->attach_player(10,2,{1,200}));
    CHECK(restored->move_player(10,{1,300}));
    const auto first=restored->move_player(10,{1,400});
    const auto second=restored->move_player(10,{1,401});
    CHECK(first&&second&&first->generation!=second->generation);
    CHECK(!restored->post_motion(*first,2,input::Move{}));
    CHECK(restored->directory().instances().at(401).scene_id==40);
    CHECK(!restored->unmount_instance(401));
    CHECK(restored->unmount_instance(400)&&restored->destroy_instance(400));
    CHECK(restored->move_player(10,{1,100}));
    CHECK(std::holds_alternative<SurfacePose>(restored->character_location(2)->placement));
    CHECK(restored->unmount_instance(401)&&restored->destroy_instance(401)&&restored->remove_definition(40));
    auto corrupted=YAML::Load(world.save());
    corrupted["instances"][0]["scene_id"]=999;
    bool refused=false;
    try{GameHost::restore(argv[1],YAML::Dump(corrupted));}catch(const std::exception&){refused=true;}
    CHECK(refused);
}
