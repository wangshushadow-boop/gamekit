#include "../server/player_session.hpp"
#include "../server/operations/catalog.hpp"
#include <set>
#include "../server/scene_frames.hpp"
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
using Op=net::Operation;

int main(int argc,char** argv){
    CHECK(argc==2);
    lan::SceneFrames frames;
    frames.prepare(42,1,{1});
    CHECK(!frames.acknowledge(42,1));
    frames.travel();
    CHECK(!frames.busy()&&frames.pending().empty());
    frames.prepare(42,2,{2});frames.sent();
    frames.travel();
    CHECK(frames.busy()&&!frames.acknowledge(41,3));
    CHECK(frames.acknowledge(42,3)&&!frames.baseline_received());
    frames.prepare(42,3,{3});frames.sent();
    CHECK(frames.acknowledge(42,3)&&frames.baseline_received());
    CHECK(!frames.acknowledge(42,3));
    const std::filesystem::path root=argv[1];
    GameHost world(root);
    world.bootstrap_world(42,22,1);
    lan::PlayerSession peer;
    CHECK(peer.join(world,true,std::string(64,'d')));
    auto original=peer.binding;
    const auto origin=original.address;
    auto surface=[&]() -> SurfaceScene& {return world.surface_scene(peer.binding.address.instance_id);};
    auto ack=[&]{return surface().movement_ack(peer.binding.session);};
    auto aim=[&]{return surface().aim_receipt(peer.binding.session);};
    bool valid_aim=false;
    auto send=[&](Op op,uint64_t seq,std::vector<int64_t> args,uint64_t serial=0,bool fast=false,uint64_t epoch=0,InstanceAddress source={}){
        const auto a=source.instance_id?source:peer.binding.address;
        net::Scope scope{a.universe_id,a.instance_id,epoch?epoch:peer.epoch};
        flatbuffers::FlatBufferBuilder buf;
        std::vector<double> axes;
        if(op==Op::I)axes={1,0,0,0,0,-1};
        if(op==Op::A){
            auto origin=surface().player_motion(peer.binding.session)->foot;
            axes={origin.x,origin.y,origin.z,0,0,valid_aim?-1.:0.};
        }
        net::finish(buf,net::Payload::Command,net::CreateCommand(buf,&scope,seq,op,serial,
            buf.CreateVector(axes),buf.CreateVector(args)).Union());
        auto* packet=net::read({buf.GetBufferPointer(),buf.GetSize()});
        CHECK(packet);
        return peer.receive(world,*packet->body_as_Command(),fast);
    };
    CHECK(send(Op::A,1,{},0,true));
    CHECK(!aim().accepted&&!aim().rejected);
    CHECK(world.update(20)&&!aim().accepted&&aim().rejected==1&&aim().error==NAUTILUS_INVALID_ARGUMENT);
    valid_aim=true;
    CHECK(send(Op::A,2,{},0,true)&&!aim().accepted);
    CHECK(world.update(20)&&aim().accepted==2&&aim().rejected==1);
    valid_aim=false;
    CHECK(send(Op::A,3,{},0,true));
    CHECK(send(Op::A,2,{},0,true));
    CHECK(world.update(20)&&aim().accepted==2&&aim().rejected==3);
    CHECK(send(Op::A,4,{})&&peer.result==NAUTILUS_INVALID_ARGUMENT&&aim().rejected==4&&aim().accepted==2);
    // 解包后立刻销毁原包。连续输入在消费前不能得到确认。
    CHECK(send(Op::I,2,{0,0,0},0,true)&&ack()==0);
    CHECK(send(Op::I,1,{0,0,0},0,true));
    CHECK(world.update(20)&&ack()==2);
    CHECK(!send(Op::I,3,{0,NAUTILUS_JUMP,0},0,true));
    CHECK(send(Op::I,4,{0,0,0},0,true));
    CHECK(send(Op::X,5,{})&&ack()==5);
    CHECK(world.update(20)&&ack()==5);
    CHECK(send(Op::K,6,{1,0},1)&&peer.asset_committed&&peer.result==NAUTILUS_OK);
    const auto receipt=world.asset_receipt(original.player_id)->id;
    CHECK(send(Op::K,7,{1,0},1)&&!peer.asset_committed&&peer.result==NAUTILUS_OK);
    CHECK(world.asset_receipt(original.player_id)->id==receipt);
    CHECK(send(Op::K,8,{2,0},1)&&!peer.asset_committed&&peer.result==NAUTILUS_STALE_REVISION);
    CHECK(!send(Op::M,9,{1,-1,0},2));
    CHECK(send(Op::O,10,{1,0,0},2)&&peer.asset_committed&&peer.result==NAUTILUS_OK);
    CHECK(send(Op::I,11,{0,0,0},0,true));
    CHECK(!send(Op::V,12,{1,22})&&!send(Op::V,12,{1,22,1})&&!send(Op::V,12,{1,0,0}));
    CHECK(send(Op::V,12,{1,9999999,0})&&peer.binding==original);
    CHECK(world.update(20)&&ack()==11);
    const auto dest=world.planets().back().data.planet_id;
    CHECK(dest!=22);
    CHECK(send(Op::I,13,{0,0,0},0,true));
    CHECK(send(Op::V,14,{1,int64_t(dest),0})&&peer.epoch==2);
    CHECK(send(Op::V,15,{1,22,0})&&peer.epoch==3&&peer.binding.address==origin);
    CHECK(peer.binding.generation!=original.generation&&!aim().accepted&&!aim().rejected);
    CHECK(send(Op::I,16,{0,0,0},0,true,1));
    CHECK(!world.post_motion(original,99,input::Move{}));
    CHECK(world.dispatch_input(original,100,input::RenameBag{0,"过期"})==NAUTILUS_DENIED);
    CHECK(world.update(20)&&ack()==0);
    CHECK(send(Op::I,17,{0,0,0},0,true));
    CHECK(world.update(20)&&ack()==17);
    CHECK(world.set_instance_activity(origin.instance_id,InstanceActivity::always));
    CHECK(send(Op::I,18,{0,0,0},0,true));
    // 队列溢出时可靠操作仍能排空已有输入，不得丢失最后一次成功确认。
    for(uint64_t serial=19;serial<=4114;++serial)CHECK(send(Op::I,serial,{0,0,0},0,true));
    CHECK(send(Op::K,4115,{1,0},3)&&peer.asset_committed&&ack()==4113);
    CHECK(send(Op::I,4116,{0,0,0},0,true));
    CHECK(!world.disconnect_player(original)&&world.disconnect_player(peer.binding));
    lan::PlayerSession next;
    CHECK(next.join(world,true,std::string(64,'d')));
    CHECK(world.update(20)&&world.surface_scene(origin.instance_id).movement_ack(next.binding.session)==0);
    peer=next;
    const auto previous=peer.binding;
    world.start_host(root,nullptr,nullptr,2);
    CHECK(world.activate_instance({1,world.destination(1,dest,0,0)->instance_id}));
    CHECK(world.schedule_host()>=2);
    // 等待超时后走同一条可靠请求路径，忙碌目标不能抢走源实例的控制权。
    CHECK(send(Op::V,1,{1,int64_t(dest),0})&&peer.result==NAUTILUS_QUEUE_FULL);
    CHECK(peer.binding==previous&&peer.reliable_seq==1);
    world.collect_host(true);
    CHECK(send(Op::V,2,{1,int64_t(dest),0})&&peer.result==NAUTILUS_OK);
    CHECK(peer.binding.address!=previous.address);
    // 未向玩家开放的菜单项不能直接执行，拒绝回执同样去重。
    CHECK(send(Op::D,3,{999999},4)&&peer.asset_committed&&peer.result==NAUTILUS_DENIED);
    CHECK(send(Op::D,4,{999999},4)&&!peer.asset_committed&&peer.result==NAUTILUS_DENIED);
    CHECK(send(Op::D,5,{999998},4)&&!peer.asset_committed&&peer.result==NAUTILUS_STALE_REVISION);
    CHECK(!send(Op::D,6,{1},5,true));
    CHECK(!send(Op::D,7,{-1},5));
    // 操作选项必须能无损地穿过 Godot 的数字表示和命令信封，且不能歧义。
    auto verify=[&]{
        std::set<std::vector<uint64_t>> selections;
        for(const auto& row:lan::operations(world,peer.binding)){
            CHECK(!row.group.empty()&&!row.title.empty()&&row.args.size()<=8);
            CHECK(bool(row.apply)==!row.args.empty());
            if(!row.apply)continue;
            CHECK(row.args.front()!=0&&selections.insert(row.args).second);
            for(auto value:row.args)CHECK(value<=9007199254740991ULL);
        }
    };
    verify();
    const auto remote=peer.binding;
    const auto home=world.directory().home(remote.player_id);
    CHECK(home&&send(Op::D,8,{1,int64_t(home),int64_t(origin.instance_id)},5)&&peer.asset_committed);
    CHECK(peer.result==NAUTILUS_OK&&world.online_players().at(remote.player_id).address==origin);
    const auto old_epoch=peer.epoch;
    peer.rebind(world.online_players().at(remote.player_id));
    CHECK(send(Op::D,9,{1,int64_t(home),int64_t(origin.instance_id)},5,false,old_epoch,remote.address));
    CHECK(!peer.asset_committed&&peer.asset_reply.result==NAUTILUS_OK&&peer.reliable_seq==8);
    CHECK(send(Op::D,10,{1,int64_t(home),int64_t(origin.instance_id)},5,false,old_epoch));
    CHECK(!peer.asset_committed&&peer.asset_reply.result==NAUTILUS_STALE_REVISION);
    verify();
}
