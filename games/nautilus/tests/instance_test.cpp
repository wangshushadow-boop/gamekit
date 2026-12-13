#include "character_checks.hpp"
#include <yaml-cpp/yaml.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

static void check_transfer(GameHost& world,const InstanceBinding& first,const InstanceBinding& second){
    // 先调度太空，等地表两人到齐后再收回写权限，无需依赖线程速度。
    world.start_host(world.data_root(),nullptr,nullptr,1);
    CHECK(world.schedule_host()==1&&world.instance_busy(200));
    const InstanceAddress ground{1,502};
    const auto a=world.attach_player(first.player_id,first.character_id,ground);
    const auto b=world.attach_player(second.player_id,second.character_id,ground);
    CHECK(a&&b);
    const auto& source=world.surface_scene(ground.instance_id);
    const auto traveler=world.capture_character(a->character_id);
    const auto peer=world.capture_character(b->character_id);
    auto pose=[&]{return std::get<SurfacePose>(world.character_location(a->character_id)->placement).pose;};
    const auto before=pose();
    const input::Move walk{scale(before.f,-1),{},0,0,0,1,true};
    CHECK(world.post_motion(*a,1,walk)&&world.post_motion(*b,1,walk));
    CHECK(!world.move_player(*a,{1,200}));
    CHECK(world.collect_host(true)==std::vector<uint64_t>{200});
    CHECK(!world.move_player(*a,{2,200})&&!world.move_player(*a,{1,999}));
    CHECK(world.move_player(*a,a->address)==a&&world.move_player(*b,b->address)==b);
    CHECK(world.entity(traveler.entity_id)->instance_id==ground.instance_id&&source.cells().find(traveler.entity_id));
    CHECK(angular(before.p,pose().p)==0&&angular(before.f,pose().f)==0);
    test::same_assets(traveler,world.capture_character(a->character_id));
    test::same_assets(peer,world.capture_character(b->character_id));
    CHECK(source.movement_ack(a->session)==0&&source.movement_ack(b->session)==0);
    CHECK(world.schedule_host()==2&&world.collect_host(true).size()==2);
    CHECK(source.movement_ack(a->session)==1&&source.movement_ack(b->session)==1);
    CHECK(angular(before.p,pose().p)>0);

    // 成功交接只撤销离场者的旧会话和待执行输入。
    const input::Move stop{{},{},0,0,0,2,true};
    CHECK(world.post_motion(*a,2,stop)&&world.post_motion(*b,2,stop));
    const auto next=world.move_player(*a,{1,200});
    CHECK(next&&next->generation!=a->generation&&!source.player_view(a->session));
    CHECK(!world.post_motion(*a,3,stop)&&!world.disconnect_player(*a));
    CHECK(!source.cells().find(traveler.entity_id)&&source.cells().find(peer.entity_id));
    CHECK(world.schedule_host()==2&&world.collect_host(true).size()==2);
    CHECK(source.movement_ack(b->session)==2&&world.instance_view(200).movement_ack(next->session)==0);
    CHECK(world.instance_view(200).cells().find(traveler.entity_id));
}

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
    CHECK(world.create_planet({7,42,1})&&world.place_planet(7,{1}));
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
    CHECK(world.create_planet({8,42,1,true})&&world.place_planet(8,{1,2000,0,0}));
    for(auto id:{501u,502u})CHECK(world.create_instance(id,10)&&world.mount_instance(id,{1,8}));
    CHECK(world.set_spawn(1,501));
    const auto key=std::string(64,'c');
    const auto p1=world.connect_player(key);
    const auto p2=world.connect_player(std::string(64,'b'));
    CHECK(p1&&p2&&p1->address.instance_id==501&&p2->address.instance_id==502);
    CHECK(world.disconnect_player(*p1));
    CHECK(world.destination(1,8,0,p2->player_id)==p2->address);
    CHECK(world.destination(1,8,0,0)==p1->address);
    const auto joined=world.move_player(*p2,p1->address);
    CHECK(joined);
    CHECK(world.login_address(key)==p1->address); // 重连优先返回原分线
    const auto reconnect=world.connect_player(key);
    CHECK(reconnect&&reconnect->address==p1->address);
    CHECK(world.disconnect_player(*reconnect));
    CHECK(world.disconnect_player(*joined));
    CHECK(world.set_spawn(1,200));
    const auto guest=world.connect_player(std::string(64,'a'));
    CHECK(guest&&guest->address.instance_id==200);
    CHECK(!world.post_motion(*guest,1,input::Aim{}));
    CHECK(world.disconnect_player(*guest));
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
    // 连续输入保持不变，下一步使用最新速度；失败或仅校验不能改动现场。
    world.apply_section("motion.movement.sprint_speed","0",false);
    CHECK(world.update(20)==1);
    CHECK(std::get<CartesianPose>(world.character_location(20)->placement).position.x==pose.position.x);
    world.apply_section("motion.movement.sprint_speed","10",false);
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
    const auto route=world.directory().lookup_destination(1,0,501);
    CHECK(route&&route->galaxy.id==1&&route->galaxy.black_hole_id==1&&route->planet_id==8);
    CHECK(route->placement&&route->placement->x==2000);
    auto restored=GameHost::restore(argv[1],world.save());
    CHECK(restored->directory().lookup_destination(1,0,501)==route);
    for(auto field:{"galaxy_id","black_hole_id"}){
        auto invalid=YAML::Load(world.save());
        invalid["universes"][0][field]=0;
        try{GameHost::restore(argv[1],YAML::Dump(invalid));CHECK(false);}catch(const std::exception&){}
    }
    CHECK(restored->drop(drop)&&restored->drop(drop)->definition=="nautilus_wood");
    CHECK(restored->entity(drop)==(EntityRecord{EntityKind::drop,400}));
    CHECK(restored->character_entity(20)==avatar);
    CHECK(std::get<CartesianPose>(restored->character_location(20)->placement).position.x==pose.position.x);
    const auto pilot=restored->attach_player(10,20,{1,200});
    CHECK(pilot);
    const input::Move rise{{0,1,0},{1,0,0},0,0,0,8,true};
    CHECK(restored->post_motion(*pilot,1,rise));
    CHECK(restored->dispatch_input(*pilot,2,input::Cancel{7,false})==NAUTILUS_DENIED);
    CHECK(restored->dispatch_input(*pilot,2,input::Cancel{7,true})==NAUTILUS_STALE_REVISION);
    CHECK(restored->dispatch_input(*pilot,3,input::Move{{1,0,0},{},0,0,0,8,true})==NAUTILUS_STALE_REVISION);
    CHECK(restored->dispatch_input(*pilot,1,input::Cancel{9,true})==NAUTILUS_DENIED);
    CHECK(restored->update(20)==1&&restored->instance_view(200).movement_ack(pilot->session)==8);
    const auto raised=std::get<CartesianPose>(restored->character_location(20)->placement);
    CHECK(raised.position.y>pose.position.y&&raised.position.x==pose.position.x&&raised.forward.x==1);
    CHECK(restored->dispatch_input(*pilot,4,input::Cancel{9,true})==NAUTILUS_OK);
    CHECK(restored->update(20)==1&&restored->instance_view(200).movement_ack(pilot->session)==9);
    CHECK(std::get<CartesianPose>(restored->character_location(20)->placement).position.y==raised.position.y);
    const auto interior=restored->move_player(*pilot,{1,300});
    CHECK(interior&&!restored->post_motion(*interior,1,rise));
    CHECK(restored->dispatch_input(*interior,1,rise)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(restored->instance_view(300).movement_ack(interior->session)==0);
    const auto first=restored->move_player(*interior,{1,400});
    CHECK(first&&restored->instance_view(400).cells().find(drop));
    CHECK(restored->instance_view(400).cells().find(avatar));
    CHECK(restored->set_instance_activity(400,InstanceActivity::always));
    const auto second=restored->move_player(*first,{1,401});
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
    CHECK(restored->move_player(*second,{1,100}));
    CHECK(restored->instance_view(100).cells().find(avatar));
    CHECK(restored->capture_character(20).entity_id==avatar&&restored->entity(avatar)->instance_id==100);
    CHECK(std::holds_alternative<SurfacePose>(restored->character_location(20)->placement));
    CHECK(restored->unmount_instance(401)&&restored->destroy_instance(401)&&restored->remove_definition(40));
    auto corrupted=YAML::Load(world.save());
    corrupted["instances"][0]["scene_id"]=999;
    bool refused=false;
    try{GameHost::restore(argv[1],YAML::Dump(corrupted));}catch(const std::exception&){refused=true;}
    CHECK(refused);
    check_transfer(world,*reconnect,*joined);
}
