#include "character_checks.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#ifdef NAUTILUS_TEST_SQLITE
#include "../server/world_store.hpp"
#include <unistd.h>
#endif

using namespace nautilus;
using test::same_assets;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

namespace {
constexpr InstanceAddress ground{1,101},space{1,200};
const std::string key_a(64,'a'),key_b(64,'b');

void prepare(GameHost& host){
    CHECK(host.create_universe(1,42)&&host.define_scene({10,SceneKind::surface,true}));
    CHECK(host.create_planet({7,42,1,true})&&host.place_planet(7,{1}));
    for(auto id:{101u,102u})CHECK(host.create_instance(id,10)&&host.mount_instance(id,{1,7}));
    CHECK(host.set_spawn(1,101)&&host.define_scene({20,SceneKind::space}));
    CHECK(host.create_instance(200,20)&&host.mount_instance(200,{1}));
    CHECK(host.create_player(11,key_a)&&host.create_character(91)&&host.assign_character_owner(11,91));
    CHECK(host.create_player(12,key_b)&&host.create_character(92)&&host.assign_character_owner(12,92));
}
void advance(GameHost& host){
    const auto count=host.schedule_host();
    CHECK(count&&host.collect_host(true).size()==count);
}
void check_identity(const InstanceBinding& a,const InstanceBinding& b){
    CHECK(a.player_id==11&&a.character_id==91&&a.address==ground);
    CHECK(b.player_id==12&&b.character_id==92&&b.address==ground);
}
void check_failed_activation(const std::filesystem::path& root){
    // 让目标地表在装配末尾的姿态校验失败。原太空实例仍应消费已入队的输入。
    bool available=true;
    GameHost host(root);
    prepare(host);
    host.start_host(root,[](void* user,const nautilus_pose_sample_request* q,nautilus_socket_frame* out)->int32_t{
        if(!*static_cast<const bool*>(user))return -1;
        *out={q->origin,{1,0,0},{0,1,0},{0,0,1}};
        return 0;
    },&available,1);
    const auto pilot=host.attach_player(11,91,space);
    CHECK(pilot);
    const auto before=host.capture_character(91);
    CHECK(host.post_motion(*pilot,1,input::Move{{1,0,0},{},0,0,0,1,true}));
    available=false;
    CHECK(!host.move_player(*pilot,ground));
    CHECK(host.online_players().at(11)==*pilot&&host.entity(before.entity_id)->instance_id==space.instance_id);
    CHECK(host.schedule_host()==1&&host.collect_host(true)==std::vector<uint64_t>{space.instance_id});
    CHECK(host.instance_view(space.instance_id).movement_ack(pilot->session)==1);
    CHECK(std::get<CartesianPose>(host.character_location(91)->placement).position.x>0);
    same_assets(before,host.capture_character(91));

    available=true;
    const auto arrival=host.move_player(*pilot,ground);
    CHECK(arrival&&arrival->generation==pilot->generation+1&&arrival->address==ground);
    CHECK(!host.move_player(*pilot,ground)&&host.move_player(*arrival,ground)==arrival);
    CHECK(host.entity(before.entity_id)->instance_id==ground.instance_id);
    same_assets(before,host.capture_character(91));
}
#ifdef NAUTILUS_TEST_SQLITE
struct Scratch {
    std::filesystem::path dir=std::filesystem::temp_directory_path()/("nautilus-trip-"+std::to_string(getpid()));
    Scratch(){CHECK(std::filesystem::create_directory(dir));}
    ~Scratch(){std::error_code ec;std::filesystem::remove_all(dir,ec);}
};
#endif
}

int main(int argc,char** argv){
    CHECK(argc==2||argc==3);
    const std::filesystem::path root=argv[1];
    check_failed_activation(root);
    auto host=std::make_unique<GameHost>(root);
    prepare(*host);
    host->start_host(root,nullptr,nullptr,2);
    // 先调度太空，保留工作线程写权限。此时地表尚未激活。
    CHECK(host->activate_instance(space)&&host->schedule_host()==1);
    const auto a=host->connect_player(key_a),line=host->connect_player(key_b);
    CHECK(a&&line&&line->address.instance_id==102);
    const auto meet=host->destination(1,0,101,12);
    CHECK(meet&&*meet==ground);
    const auto b=host->move_player(*line,*meet);
    CHECK(b);
    check_identity(*a,*b);
    CHECK(!host->destination(1,7,101,11)&&!host->destination(2,0,101,11));
    const auto before=host->capture_character(91),peer=host->capture_character(92);
    CHECK(before.entity_id!=peer.entity_id);
    auto& surface=host->surface_scene(101);
    CHECK(surface.player_view(a->session)->self==before.entity_id&&surface.player_view(b->session)->self==peer.entity_id);
    const auto forward=std::get<SurfacePose>(host->character_location(91)->placement).pose.f;
    const input::Move walk{forward,{},0,0,0,1,true};
    CHECK(host->post_motion(*a,1,walk)&&host->post_motion(*b,1,walk));
    CHECK(host->instance_busy(200)&&!host->move_player(*a,space));
    bool committed=true;
    CHECK(host->transact_world(*a,1,"D 1 200",[]{return true;},committed)==NAUTILUS_DENIED&&!committed);
    CHECK(host->collect_host(true)==std::vector<uint64_t>{200});
    auto wrong=*a;
    wrong.session=b->session;
    CHECK(!host->move_player(wrong,space));
    CHECK(host->online_players().at(11)==*a&&host->online_players().at(12)==*b);
    same_assets(before,host->capture_character(91));
    advance(*host);
    CHECK(surface.movement_ack(a->session)==1&&surface.movement_ack(b->session)==1);
    CHECK(host->dispatch_input(*a,2,input::Cancel{2,true})==NAUTILUS_OK);
    CHECK(host->dispatch_input(*a,3,walk)==NAUTILUS_STALE_REVISION&&surface.movement_ack(a->session)==2);

#ifdef NAUTILUS_TEST_SQLITE
    Scratch scratch;
    const auto file=scratch.dir/"world.sqlite3";
    std::unique_ptr<lan::WorldStore> store;
    if(argc==3){
        CHECK(std::string_view(argv[2])=="sqlite");
        store=std::make_unique<lan::WorldStore>(file);
        store->checkpoint(*host);
    }
#else
    CHECK(argc==2);
#endif
    const auto helmet=std::ranges::find(before.stacks,"nautilus_helmet",&SavedStack::definition_id);
    CHECK(helmet!=before.stacks.end());
    const auto item=helmet->item_id;
    const std::string request="E "+std::to_string(item)+" "+std::to_string(NAUTILUS_SLOT_HEAD);
    const asset::Command equip=asset::Equip{item,NAUTILUS_SLOT_HEAD};
    CHECK(host->transact_asset(*a,4,1,request,equip,committed)==NAUTILUS_OK&&committed);
    const auto equipped=host->capture_character(91);
    CHECK(std::ranges::any_of(equipped.equipped,[&](auto& e){return e.item_id==item&&e.slot==NAUTILUS_SLOT_HEAD;}));
    CHECK(test::instances(equipped)==test::instances(before)&&equipped.gold==before.gold);
#ifdef NAUTILUS_TEST_SQLITE
    if(store)store->commit_asset(*host,11);
#endif
    const auto revision=surface.inventory_revision();
    const asset::Command invalid=asset::Move{item,999,0};
    CHECK(host->transact_asset(*a,5,2,"M "+std::to_string(item)+" 999 0",invalid,committed)==NAUTILUS_INVALID_ARGUMENT&&committed);
    CHECK(surface.inventory_revision()==revision);
    same_assets(equipped,host->capture_character(91));
    CHECK(host->transact_asset(*a,6,1,request,equip,committed)==NAUTILUS_OK&&!committed);
#ifdef NAUTILUS_TEST_SQLITE
    if(store){
        store->commit_asset(*host,11);
        const auto loaded=store->load(root);
        same_assets(equipped,loaded->capture_character(91));
        CHECK(loaded->asset_receipt(11)->serial==2);
    }
#endif
    // 以权威固定步的动作结果为准，不能只检查命令入队成功。
    const input::Move attack{{},{},0,NAUTILUS_ATTACK_PRESS,0,3,true};
    CHECK(host->dispatch_input(*a,7,attack)==NAUTILUS_OK);
    advance(*host);
    CHECK(std::ranges::any_of(surface.action_results(a->session),[](const auto& r){
        return r.command==NAUTILUS_ATTACK_PRESS&&r.decision==NAUTILUS_ACTION_ACCEPTED;
    }));
    const auto baseline=host->capture_character(91);
    CHECK(host->post_motion(*a,8,input::Move{forward,{},0,0,0,4,true}));
    std::optional<GameHost::Binding> away;
    const std::string depart="D 1 200";
    auto transfer=[&]{away=host->move_player(*a,space);return away.has_value();};
    CHECK(host->transact_world(*a,4,depart,transfer,committed)==NAUTILUS_STALE_REVISION&&!committed&&!away);
    CHECK(host->transact_world(host->online_players().at(11),3,depart,transfer,committed)==NAUTILUS_OK&&committed);
    CHECK(away&&away->address==space&&!surface.player_view(a->session));
    CHECK(host->asset_receipt(11)->scope==AssetWriteScope::character_and_scene);
    CHECK(host->replay_asset(*away,3,ground,depart)==NAUTILUS_OK);
    CHECK(host->replay_asset(*away,3,space,depart)==NAUTILUS_STALE_REVISION);
    int calls=0;
    auto reject=[&]{++calls;return false;};
    CHECK(host->transact_world(*a,4,"D 2",reject,committed)==NAUTILUS_DENIED&&!committed&&!calls);
    CHECK(host->transact_world(*away,4,"D 2",reject,committed)==NAUTILUS_DENIED&&committed);
    CHECK(host->transact_world(*away,4,"D 2",reject,committed)==NAUTILUS_DENIED&&!committed);
    CHECK(host->transact_world(*away,4,"D 3",reject,committed)==NAUTILUS_STALE_REVISION&&!committed&&calls==1);
    CHECK(!host->post_motion(*a,9,walk)&&host->instance_view(200).movement_ack(away->session)==0);
    CHECK(!host->disconnect_player(*a)&&host->dispatch_input(*a,8,attack)==NAUTILUS_DENIED);
    CHECK(host->transact_asset(*a,9,3,request,equip,committed)==NAUTILUS_DENIED&&!committed);
    CHECK(host->replay_asset(*away,1,ground,request)==NAUTILUS_OK);
    CHECK(host->replay_asset(*away,1,space,request)==NAUTILUS_STALE_REVISION);
    CHECK(host->replay_asset(*b,1,ground,request)==NAUTILUS_STALE_REVISION);
    CHECK(host->post_motion(*away,1,input::Move{{1,0,0},{},0,0,0,1,true}));
    CHECK(host->post_motion(*b,2,input::Move{forward,{},0,0,0,2,true}));
    advance(*host);
    CHECK(surface.movement_ack(b->session)==2&&host->instance_view(200).movement_ack(away->session)==1);
    const auto x=std::get<CartesianPose>(host->character_location(91)->placement).position.x;
    CHECK(x>0&&host->disconnect_player(*away)&&host->entity(baseline.entity_id)->instance_id==0);
    const auto again=host->connect_player(key_a);
    CHECK(again&&again->address==space&&again->generation!=away->generation);
    CHECK(std::get<CartesianPose>(host->character_location(91)->placement).position.x==x);
    CHECK(!host->post_motion(*away,2,walk)&&!host->disconnect_player(*away));
    const auto back=host->move_player(*again,ground);
    CHECK(back&&back->generation!=a->generation);
    check_identity(*back,*b);
    auto stale=*back;
    stale.generation=a->generation;
    CHECK(!host->move_player(stale,space)&&!host->post_motion(stale,1,walk));
    CHECK(!host->move_player(*a,space)&&!host->move_player(*away,ground));
    CHECK(host->dispatch_input(*a,10,attack)==NAUTILUS_DENIED&&surface.movement_ack(back->session)==0);
    same_assets(baseline,host->capture_character(91));
    same_assets(peer,host->capture_character(92));

    // 销毁旧宿主和写队列，重新打开同一份持久数据。
#ifdef NAUTILUS_TEST_SQLITE
    if(store){
        store->checkpoint(*host);
        store->wait();
        store.reset();
        host.reset();
        store=std::make_unique<lan::WorldStore>(file);
        host=store->load(root);
    }else
#endif
    {
        const auto save=host->save();
        host.reset();
        host=GameHost::restore(root,save,false);
    }
    CHECK(host);
    host->start_host(root,nullptr,nullptr,2);
    const auto restored=host->connect_player(key_a),other=host->connect_player(key_b);
    CHECK(restored&&other);
    check_identity(*restored,*other);
    CHECK(restored->generation>back->generation&&!host->disconnect_player(*a)&&!host->disconnect_player(*back));
    CHECK(host->replay_asset(*restored,1,ground,request)==NAUTILUS_OK);
    CHECK(host->asset_receipt(11,2)->result==NAUTILUS_INVALID_ARGUMENT);
    CHECK(host->asset_receipt(11)->serial==4&&host->replay_asset(*restored,4,space,"D 2")==NAUTILUS_DENIED);
    CHECK(host->transact_world(*restored,3,depart,reject,committed)==NAUTILUS_OK&&!committed&&calls==1);
    CHECK(!host->asset_receipt(12));
    same_assets(baseline,host->capture_character(91));
    same_assets(peer,host->capture_character(92));
}
