#include "nautilus/game_host.hpp"
#include <yaml-cpp/yaml.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

int main(int argc,char** argv){
    CHECK(argc==2);
    // 编号耗尽后拒绝回绕。注销、移交都必须匹配实体类型和原归属。
    EntityRegistry registry(EntityRegistry::limit);
    CHECK(registry.restore(17,EntityKind::character,200));
    CHECK(!registry.restore(17,EntityKind::npc,300));
    registry.finish_restore();
    CHECK(!registry.transfer(17,{EntityKind::character,300},100));
    CHECK(!registry.retire(17,{EntityKind::drop,200}));
    CHECK(registry.retire(17,{EntityKind::character,200}));
    CHECK(!registry.restore(17,EntityKind::character,200));
    CHECK(registry.create(EntityKind::npc,300)==EntityRegistry::limit);
    bool exhausted=false;
    try{registry.create(EntityKind::npc,300);}catch(const std::overflow_error&){exhausted=true;}
    CHECK(exhausted&&!registry.lookup(0));
    auto source=std::make_shared<EntityRegistry>();
    {
        SceneEntities candidate(source,10,nullptr);
        CHECK(candidate.spawn(EntityKind::npc)==1);
    }
    CHECK(!source->lookup(1)&&source->next()==2);
    GameHost world(argv[1]);
    CHECK(world.create_universe(1,42));
    CHECK(!world.create_instance(1,999));
    CHECK(world.define_scene({10,SceneKind::surface,true}));
    CHECK(!world.define_scene({10,SceneKind::interior}));
    CHECK(world.create_planet({7,42,NAUTILUS_FOREST})&&world.place_planet(7,{1}));
    CHECK(world.create_instance(100,10)&&world.mount_instance(100,{1,7}));
    CHECK(world.create_instance(101,10)&&!world.mount_instance(101,{1,7}));
    CHECK(world.destroy_instance(101)&&!world.remove_definition(10));
    CHECK(!world.destination(1,0,100,0)); // 不得绕过私人星球入口
    CHECK(!world.destination(1,7,100,0)&&!world.destination(1,0,0,0));
    CHECK(world.destination(1,7,0,0)==(InstanceAddress{1,100}));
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
    CHECK(world.destination(1,0,400,0)==(InstanceAddress{1,400})&&!world.destination(2,0,400,0));
    CHECK(world.create_planet({8,42,NAUTILUS_FOREST,true})&&world.place_planet(8,{1,2000,0,0}));
    for(auto id:{501u,502u})CHECK(world.create_instance(id,10)&&world.mount_instance(id,{1,8}));
    CHECK(world.set_spawn(1,501));
    const auto key=std::string(64,'c');
    const auto p1=world.connect_player(key);
    const auto p2=world.connect_player(std::string(64,'b'));
    CHECK(p1&&p2&&p1->address.instance_id==501&&p2->address.instance_id==502);
    world.disconnect_player(p1->player_id);
    CHECK(world.destination(1,8,0,p2->player_id)==p2->address);
    CHECK(world.destination(1,8,0,0)==p1->address);
    CHECK(world.move_player(p2->player_id,p1->address));
    CHECK(world.login_address(key)==p1->address); // 重连优先返回原分线
    const auto reconnect=world.connect_player(key);
    CHECK(reconnect&&reconnect->address==p1->address);
    world.disconnect_player(p1->player_id);
    world.disconnect_player(p2->player_id);
    CHECK(world.set_spawn(1,200));
    const auto guest=world.connect_player(std::string(64,'a'));
    CHECK(guest&&guest->address.instance_id==200);
    CHECK(!world.post_motion(*guest,1,input::Aim{}));
    world.disconnect_player(guest->player_id);
    CHECK(world.create_player(10)&&world.create_character(20,nullptr,false)&&world.assign_character_owner(10,20));
    CHECK(!world.place_character(20,{1,200},SurfacePose{}));
    CHECK(!world.place_character(20,{1,100},CartesianPose{}));
    CHECK(world.place_character(20,{1,200},CartesianPose{{5,2,3}}));
    const auto start=world.control_character(10,20);
    CHECK(start);
    CHECK(world.post_motion(*start,1,input::Move{{1,0,0},{},0,0,0,1,true}));
    CHECK(world.update(20)==1);
    auto pose=std::get<CartesianPose>(world.character_location(20)->placement);
    CHECK(pose.position.x>5&&pose.position.y==2);
    const auto avatar=world.character_entity(20);
    const auto& space=world.instance_view(200).cells();
    const auto original=space.find(avatar).value();
    for(int i=0;i<100;++i)CHECK(world.update(20)==1);
    pose=std::get<CartesianPose>(world.character_location(20)->placement);
    CHECK(space.find(avatar)->cell!=original.cell);
    CHECK(space.within(original.position,.1).empty());
    CHECK(space.within(pose.position,.001).at(0).id==avatar);
    CHECK(world.create_character(99));
    const auto retired=world.character_entity(99);
    CHECK(world.destroy_character(99)&&!world.entity(retired));
    CHECK(world.create_character(99)&&world.character_entity(99)>retired);
    CHECK(!world.spawn_drop({1,200},{"nautilus_wood",2,SurfacePose{}}));
    CHECK(!world.spawn_drop({1,200},{"missing",2,CartesianPose{}}));
    const auto drop=world.spawn_drop({1,200},{"nautilus_wood",2,CartesianPose{}});
    CHECK(drop&&world.drop(drop)->quantity==2&&space.find(drop)->layer==Layer::drop);
    CHECK(world.activate_instance({1,400}));
    CHECK(!world.instance_view(400).cells().find(drop));
    CHECK(!world.move_drop(drop,{1,300},{1,400},CartesianPose{}));
    CHECK(!world.move_drop(drop,{1,200},{1,100},CartesianPose{}));
    CHECK(world.move_drop(drop,{1,200},{1,400},CartesianPose{}));
    CHECK(!space.find(drop)&&world.instance_view(400).cells().find(drop));
    CHECK(world.deactivate_instance(400));
    CHECK(!world.destroy_drop(drop,{1,200}));
    CHECK(!world.destroy_drop(avatar,{1,200}));
    auto restored=GameHost::restore(argv[1],world.save());
    CHECK(restored->drop(drop)&&restored->drop(drop)->definition=="nautilus_wood");
    CHECK(restored->entity(drop)==(EntityRecord{EntityKind::drop,400}));
    CHECK(restored->character_entity(20)==avatar);
    CHECK(std::get<CartesianPose>(restored->character_location(20)->placement).position.x==pose.position.x);
    CHECK(restored->attach_player(10,20,{1,200}));
    CHECK(restored->move_player(10,{1,300}));
    const auto first=restored->move_player(10,{1,400});
    CHECK(restored->instance_view(400).cells().find(drop));
    CHECK(restored->instance_view(400).cells().find(avatar));
    CHECK(restored->set_instance_activity(400,InstanceActivity::always));
    const auto second=restored->move_player(10,{1,401});
    CHECK(!restored->instance_view(400).cells().find(avatar));
    CHECK(restored->instance_view(401).cells().find(avatar));
    CHECK(!restored->instance_view(401).cells().find(drop));
    CHECK(restored->set_instance_activity(400,InstanceActivity::on_demand));
    CHECK(first&&second&&first->generation!=second->generation);
    CHECK(!restored->post_motion(*first,2,input::Move{}));
    CHECK(restored->directory().instances().at(401).scene_id==40);
    CHECK(!restored->unmount_instance(401));
    CHECK(restored->unmount_instance(400)&&restored->destroy_instance(400));
    CHECK(!restored->drop(drop)&&!restored->entity(drop));
    const auto replacement=restored->spawn_drop({1,100},{"nautilus_wood",2,SurfacePose{}});
    CHECK(replacement>drop&&restored->destroy_drop(replacement,{1,100}));
    CHECK(!restored->entity(replacement)&&!restored->destroy_drop(replacement,{1,100}));
    CHECK(restored->move_player(10,{1,100}));
    CHECK(restored->instance_view(100).cells().find(avatar));
    CHECK(restored->capture_character(20).entity_id==avatar&&restored->entity(avatar)->instance_id==100);
    CHECK(std::holds_alternative<SurfacePose>(restored->character_location(20)->placement));
    CHECK(restored->unmount_instance(401)&&restored->destroy_instance(401)&&restored->remove_definition(40));
    auto corrupted=YAML::Load(world.save());
    corrupted["instances"][0]["scene_id"]=999;
    bool refused=false;
    try{GameHost::restore(argv[1],YAML::Dump(corrupted));}catch(const std::exception&){refused=true;}
    CHECK(refused);
}
