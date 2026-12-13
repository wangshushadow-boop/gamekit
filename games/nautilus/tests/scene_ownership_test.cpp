#include "building_ids.hpp"
#include "character_checks.hpp"
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <iostream>
#include <set>
#define CHECK(expr) do{if(!(expr)){std::cerr<<__LINE__<<": "<<#expr<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

using namespace nautilus::test;
static void check_respawn_identity(const std::filesystem::path& root){
    CharacterDomain domain(root,load_game_config(root),std::make_shared<gamekit::inventory::ItemIdSequence>());
    CHECK(domain.create(11,22)&&domain.create(22,33));
    const auto first=domain.capture(11),second=domain.capture(22);
    bool rejected=false;
    try{domain.renew_body(*domain.find(22),first.entity_id);}
    catch(const std::logic_error&){rejected=true;}
    CHECK(rejected);
    domain.renew_body(*domain.find(11),first.entity_id);
    same_assets(first,domain.capture(11));
    same_assets(second,domain.capture(22));
}
static void check_session_control(const std::filesystem::path& root){
    // 刻意让主角色的实体编号与副角色的持久编号相同。
    GameHost world(root,1,202);
    const InstanceAddress space{world.universe_id(),7};
    const std::string key(64,'c');
    CHECK(world.create_universe(space.universe_id,42)&&world.define_scene({5,SceneKind::space}));
    CHECK(world.create_instance(7,5)&&world.mount_instance(7,{space.universe_id,0})&&world.set_spawn(space.universe_id,7));
    CHECK(world.create_player(10,key)&&world.create_player(20));
    for(auto id:{101u,202u})CHECK(world.create_character(id)&&world.assign_character_owner(10,id));
    const auto main=world.capture_character(101),alternate=world.capture_character(202);
    CHECK(main.entity_id==202&&alternate.entity_id!=202);
    CHECK(!world.attach_player(20,101,space));
    world.start_host(root,nullptr,nullptr,1);
    const auto first=world.connect_player(key);
    CHECK(first&&first->character_id==101&&!world.connect_player(key));
    CHECK(!world.attach_player(10,202,space)&&!world.character_location(202));
    const input::Move move{{1,0,0},{},0,0,0,1,true};
    CHECK(world.post_motion(*first,1,move)&&world.schedule_host()==1);
    // collect 前，即使工作线程已经完成，也不能读写场景。
    CHECK(!world.disconnect_player(*first)&&!world.release_player_control(10));
    CHECK(!world.select_local_view(10)&&!world.set_character_controller(101,ControllerKind::ai));
    CHECK(world.collect_host(true).size()==1&&world.instance_view(7).movement_ack(first->session)==1);
    CHECK(world.release_player_control(10,ControllerKind::ai));
    CHECK(world.schedule_host()==1);
    CHECK(!world.control_character(10,101)&&!world.attach_player(10,101,space));
    CHECK(world.collect_host(true).size()==1);
    const auto switched=world.attach_player(10,202,space);
    CHECK(switched&&switched->character_id==202&&switched->generation>first->generation);
    CHECK(!world.disconnect_player(*first)&&!world.post_motion(*first,2,move));
    CHECK(world.post_motion(*switched,1,move)&&world.disconnect_player(*switched));
    CHECK(world.entity(alternate.entity_id)->instance_id==0&&world.entity(main.entity_id)->instance_id==7);
    CHECK(!world.instance_view(7).cells().find(alternate.entity_id)&&world.instance_view(7).cells().find(main.entity_id));
    const auto resumed=world.connect_player(key);
    CHECK(resumed&&resumed->character_id==101&&resumed->generation>switched->generation);
    CHECK(world.disconnect_player(*resumed)&&world.entity(main.entity_id)->instance_id==0);
    CHECK(world.schedule_host()==0&&world.login_address(key)==space);
    // 场景休眠后可复用会话号，代次必须挡住旧输入和迟到的断连。
    const auto login=world.connect_player(key);
    CHECK(login&&login->session==first->session&&login->generation>resumed->generation);
    CHECK(!world.disconnect_player(*first)&&!world.post_motion(*first,2,move));
    CHECK(world.dispatch_input(*first,2,move)==NAUTILUS_DENIED);
    CHECK(world.post_motion(*login,1,move)&&world.schedule_host()==1);
    CHECK(world.collect_host(true).size()==1&&world.instance_view(7).movement_ack(login->session)==1);
    CHECK(world.directory().characters().size()==2);
    same_assets(main,world.capture_character(101));
    same_assets(alternate,world.capture_character(202));
}
static void check_planet_control(){
    WorldDirectory world;
    CHECK(world.add(PlayerRecord{101,{}})&&world.add(PlayerRecord{202,{}}));
    CHECK(world.add(PlanetRecord{1,0,1})&&world.add(PlanetRecord{2,42,1,true}));
    CHECK(!world.own_planet(2,101)&&!world.own_planet(1,303));
    CHECK(world.own_planet(1,101)&&world.set_home(101,1));
    CHECK(!world.own_planet(1,202)&&!world.transfer_planet(1,202,101));
    CHECK(world.home(101)==1&&world.owned_count(101)==1);
    CHECK(world.transfer_planet(1,101,202));
    CHECK(!world.home(101)&&!world.home(202)&&world.owner(1)==202);
    CHECK(world.set_home(202,1)&&world.release_planet(1));
    CHECK(!world.owner(1)&&!world.home(202)&&world.planets().at(1).abandoned);
    CHECK(world.own_planet(1,101)&&!world.planets().at(1).abandoned);
}
int main(int argc,char** argv){
    check_planet_control();
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    check_respawn_identity(root);
    check_session_control(root);
    GameHost world(root);
    const auto universe=world.universe_id();
    const InstanceAddress a{universe,11},b{universe,22},space{universe,33};
    CHECK(world.create_universe(universe,42));
    CHECK(world.create_planet({77,42,1,true})&&world.place_planet(77,{universe,0,0,0}));
    // 同星球的两个运行实例不能互相借用时钟、玩家、商人或物理空间。
    CHECK(world.define_scene({100,SceneKind::surface,true}));
    for(auto scene:{a,b}){
        CHECK(world.create_instance(scene.instance_id,100));
        CHECK(world.mount_instance(scene.instance_id,{universe,77}));
    }
    CHECK(world.define_scene({300,SceneKind::space})&&world.create_instance(33,300)&&world.mount_instance(33,{universe,0}));
    for(auto id:{101u,202u,303u}){
        CHECK(world.create_player(id)&&world.create_character(id+1,nullptr,false));
        CHECK(world.assign_character_owner(id,id+1));
    }
    const auto one=world.attach_player(101,102,a);
    CHECK(one&&world.select_local_view(101));
    CHECK(world.practice_profession(*one,{7,{10,20}},12,1));
    CHECK(world.practice_profession(*one,{7,{10,20}},12,1));
    CHECK(!world.practice_profession(*one,{7,{10,20}},13,1));
    CHECK(world.profession_progress(102,7)->proficiency==12);
    const auto resumed=GameHost::restore(root,world.save());
    CHECK(resumed->profession_progress(102,7)==world.profession_progress(102,7));
    CHECK(world.update(10)==0);
    const auto two=world.attach_player(202,203,b);
    CHECK(two&&!world.place_character(102,b));
    auto& first=world.surface_scene(11);
    auto& second=world.surface_scene(22);
    std::set<EntityId> seen;
    auto verify=[&](EntityId id,EntityKind kind,uint64_t owner){
        CHECK(id&&seen.insert(id).second);
        CHECK(world.entity(id)==(EntityRecord{kind,owner}));
    };
    for(auto id:{102u,203u,304u})verify(world.character_entity(id),EntityKind::character,id==102?11:id==203?22:0);
    auto check_surface=[&](uint64_t owner){
        const auto state=world.surface_scene(owner).capture_planet(0);
        CHECK(!state.spawns.empty());
        for(auto spawn:state.spawns)verify(spawn.id,spawn.kind,owner);
        for(auto id:state.resource_ids)verify(id,EntityKind::resource,owner);
        for(auto bush:state.bushes)verify(bush.id,EntityKind::bush,owner);
        return state;
    };
    const auto initial=check_surface(11);
    check_surface(22);
    CHECK(world.update(10)==1&&first.tick()==1&&second.tick()==0);
    CHECK(world.update(10)==0&&first.tick()==1&&second.tick()==1);
    const auto revision=second.inventory_revision();
    const auto other=world.capture_character(203);
    CHECK(!world.create_character(900,&other)&&!world.directory().characters().contains(900));
    CHECK(world.grant_starter_items(102));
    CHECK(world.dispatch_input(*one,1,input::RenameBag{0,"远行"})==NAUTILUS_OK);
    const auto delta=YAML::Load(world.save_delta(0,true));
    CHECK(delta["characters"].size()==1&&delta["characters"][0]["character_id"].as<uint64_t>()==102);
    CHECK(delta["asset_transactions"].size()==1&&delta["instances"].size()==0);
    CHECK(first.bind_quickslot(2,NAUTILUS_GEAR_TOOL+1)==NAUTILUS_OK);
    CHECK(second.inventory_revision()==revision);
    same_assets(other,world.capture_character(203));
    CHECK(!world.deactivate_instance(11));
    CHECK(!world.move_player(*one,space)&&first.player_view(one->session));
    // 目标场景挂载失败时清除候选资产，允许同一角色之后重试。
    auto invalid=SurfacePose{};
    invalid.pose.p={};
    CHECK(!world.place_character(304,b,invalid)&&!world.character_location(304));
    CHECK(world.place_character(304,b,{},ControllerKind::ai));
    CHECK(world.remove_character_from_scene(304));
    CHECK(first.submit_player(one->session,2,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(second.submit_player(two->session,1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    world.update(20);
    auto changes=YAML::Load(world.save_delta(0,true));
    std::set<uint64_t> updated;
    for(const auto& row:changes["asset_transactions"]){
        const auto id=row["character_id"].as<uint64_t>();
        CHECK(row["instance_id"].as<uint64_t>()==(id==102?11:22));
        updated.insert(id);
    }
    CHECK(updated.size()==2&&updated.contains(102)&&updated.contains(203));
    CHECK(changes["instances"].size()==2);
    // 回执文本只用于幂等比对，保存范围由实际命令类型决定。
    bool committed=false;
    CHECK(world.transact_asset(*one,3,1,"create",asset::Organization{1,0,0},committed)==NAUTILUS_OK&&committed);
    const auto organization=YAML::Load(world.save_delta(101));
    CHECK(organization["organizations"].size()==1&&organization["instances"].size()==0&&organization["characters"].size()==0);
    CHECK(world.organization_action(101,2,202,0)==NAUTILUS_OK);
    CHECK(world.organization_action(202,3,101,0)==NAUTILUS_OK);
    CHECK(first.player_craft(one->session,3,test_buildings::warehouse)==NAUTILUS_CRAFTED);
    CHECK(first.player_build(one->session,4,test_buildings::warehouse,0,NAUTILUS_ASSET_SHARED)==NAUTILUS_PLACED);
    CHECK(second.buildings().empty());
    const auto building=first.buildings().front().id;
    verify(building,EntityKind::building,11);
    CHECK(first.cells().find(building).value().layer==Layer::building&&!second.cells().find(building));
    CHECK(first.cells().find(initial.spawns.front().id)&&!second.cells().find(initial.spawns.front().id));
    const auto before=world.capture_character(102),peer=world.capture_character(203);
    CHECK(before.quickslots[2]!=0);
    for(auto id:instances(before))CHECK(!instances(peer).contains(id));
    CHECK(world.set_instance_activity(11,InstanceActivity::always));
    auto joined=world.move_player(*one,b);
    CHECK(world.entity(before.entity_id)->instance_id==22);
    CHECK(!first.cells().find(before.entity_id)&&second.cells().find(before.entity_id));
    CHECK(joined&&!first.player_view(one->session)&&second.player_view(joined->session));
    same_assets(before,world.capture_character(102));
    same_assets(peer,world.capture_character(203));
    CHECK(world.set_instance_activity(11,InstanceActivity::on_demand));
    CHECK(!world.deactivate_instance(11));
    auto back=world.move_player(*joined,a);
    CHECK(back&&world.local_surface().buildings().size()==1);
    CHECK(world.entity(before.entity_id)->instance_id==11);
    const auto after=world.local_surface().capture_planet(0);
    CHECK(after.spawns.size()==initial.spawns.size()&&after.resource_ids==initial.resource_ids);
    for(size_t i=0;i<after.spawns.size();++i)CHECK(after.spawns[i].id==initial.spawns[i].id);
    CHECK(after.bushes.front().id==initial.bushes.front().id);
    for(auto id:after.resource_ids)CHECK(world.local_surface().cells().find(id).value().layer==Layer::resource);
    CHECK(world.local_surface().cells().find(building));
    CHECK(world.local_surface().cells().find(before.entity_id)&&!second.cells().find(before.entity_id));
    same_assets(before,world.capture_character(102));
    auto visit=world.move_player(*two,a);
    CHECK(visit);
    nautilus_asset_access rights{};BuildingActions actions{};
    CHECK(world.local_surface().player_building_access(visit->session,building,rights,actions)==NAUTILUS_OK);
    CHECK(rights.organization==101&&rights.permissions);
    CHECK(world.organization_action(101,5,202,NAUTILUS_ASSET_VIEW)==NAUTILUS_OK);
    CHECK(world.local_surface().player_building_access(visit->session,building,rights,actions)==NAUTILUS_OK);
    CHECK(rights.permissions==NAUTILUS_ASSET_VIEW&&!actions.deposit&&!actions.withdraw);
    // 资产管理权和领导资格独立，赋予全部资产权限也不能移除领导。
    CHECK(world.organization_action(101,5,202,NAUTILUS_ASSET_ALL)==NAUTILUS_OK);
    CHECK(world.organization_action(202,5,101,0)==NAUTILUS_DENIED);
    auto with_member=GameHost::restore(root,world.save());
    const auto* member=with_member->organizations().membership(202);
    CHECK(member&&member->organization==101&&asset_rights(member->role)==NAUTILUS_ASSET_ALL);
    CHECK(!with_member->organizations().leader(202));
    CHECK(world.organization_action(202,4,0,0)==NAUTILUS_OK);
    CHECK(world.local_surface().player_building_access(visit->session,building,rights,actions)==NAUTILUS_OK&&!rights.permissions);
    CHECK(world.organization_action(101,2,202,0)==NAUTILUS_OK);
    CHECK(world.disconnect_player(*visit));
    same_assets(peer,world.capture_character(203));
    CHECK(world.attach_player(202,203,b));
    // 领地归属与公共场景无关，读档重建后仍由原拥有者决定是否放弃。
    CHECK(!world.claim_planet(101,77));
    CHECK(world.create_planet({88,24,1})&&world.place_planet(88,{universe,2000,0,0}));
    CHECK(world.claim_planet(101,88)&&!world.claim_planet(202,88));
    auto restored=GameHost::restore(root,world.save());
    CHECK(restored->directory().owner(88)==101&&restored->directory().home(101)==88);
    CHECK(!restored->abandon_planet(202,88)&&restored->abandon_planet(101,88));
    CHECK(!restored->directory().home(101)&&world.directory().owner(88)==101);
    const auto* pending=restored->organizations().invitation(202);
    CHECK(pending&&pending->organization==101&&!restored->organizations().membership(202));
    same_assets(before,restored->capture_character(102));
    same_assets(peer,restored->capture_character(203));
    CHECK(restored->character_location(203)->address==b);
    const auto guest=restored->attach_player(202,203,b);
    CHECK(guest&&restored->move_player(*guest,a));
    same_assets(peer,restored->capture_character(203));
    for(auto id:seen)CHECK(restored->entity(id)&&restored->entity(id)->kind==world.entity(id)->kind);
    auto rejects=[&](auto corrupt){
        auto data=YAML::Load(world.save());corrupt(data);
        try{GameHost::restore(root,YAML::Dump(data));}catch(const std::exception&){return true;}
        return false;
    };
    CHECK(rejects([](YAML::Node n){n["schema_version"]=19;}));
    CHECK(rejects([](YAML::Node n){n.remove("binding_generation");}));
    CHECK(rejects([](YAML::Node n){n["asset_transactions"][0]["scope"]=99;}));
    CHECK(rejects([&](YAML::Node n){n["characters"][0]["entity_id"]=building;}));
    CHECK(rejects([&](YAML::Node n){n["instances"][1]["data"]["progress"]["resource_ids"][0]=initial.resource_ids[0];}));
    CHECK(rejects([&](YAML::Node n){n["next_entity_id"]=building;}));
    CHECK(rejects([](YAML::Node n){n["characters"][0]["entity_id"]=0;}));
    auto damaged=YAML::Load(world.save());
    auto rows=damaged["characters"];
    rows[1]["stacks"][0]["item_id"]=rows[0]["stacks"][0]["item_id"].as<uint64_t>();
    bool rejected=false;
    try{GameHost::restore(root,YAML::Dump(damaged));}catch(const std::exception&){rejected=true;}
    CHECK(rejected);
}
