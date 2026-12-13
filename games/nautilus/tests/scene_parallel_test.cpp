#include "nautilus/game_host.hpp"
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <cstdlib>
#include <future>
#include <iostream>
#include <mutex>
#include <set>
#include <thread>

using namespace nautilus;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

namespace {
template<class Error> bool rejects(auto operation){
    try{operation();}catch(const Error&){return true;}
    return false;
}
// 让运动系统在写入本步状态后拒绝垂直反馈。
int32_t invalid_vertical(void*,double,double,double,double,double[2]){return 1;}

// 两个场景在实际运动回调中会合，串行执行、提前返回或同一线程重复领取都不能通过。
struct Meeting {
    std::mutex mutex;
    std::condition_variable ready;
    std::set<std::thread::id> threads;
    bool timed_out=false;
    static int32_t move(void* user,const gamekit_surface_motion_request* q,const double*,uint32_t,gamekit_surface_motion_result* out){
        auto& meeting=*static_cast<Meeting*>(user);
        std::unique_lock lock(meeting.mutex);
        meeting.threads.insert(std::this_thread::get_id());
        meeting.ready.notify_all();
        if(!meeting.ready.wait_for(lock,std::chrono::seconds(3),[&]{return meeting.timed_out||meeting.threads.size()==2;}))
            meeting.timed_out=true;
        std::memcpy(out->p,q->p,sizeof(out->p));std::memcpy(out->f,q->f,sizeof(out->f));
        out->blocked=1;
        return 0;
    }
    static int32_t vertical(void*,double height,double speed,double,double,double out[2]){
        out[0]=height;out[1]=speed;return 0;
    }
};
// 由宿主主动放行慢场景，无需依赖机器快慢来推测是否存在全局屏障。
struct Gate {
    std::promise<void> started,release;
    bool entered=false;
    static int32_t move(void* user,const gamekit_surface_motion_request* q,const double*,uint32_t,gamekit_surface_motion_result* out){
        auto& gate=*static_cast<Gate*>(user);
        if(!gate.entered){
            gate.entered=true;
            gate.started.set_value();
            CHECK(gate.release.get_future().wait_for(std::chrono::seconds(10))==std::future_status::ready);
        }
        std::memcpy(out->p,q->p,sizeof(out->p));std::memcpy(out->f,q->f,sizeof(out->f));out->blocked=1;
        return 0;
    }
};
}
int main(int argc,char** argv){
    CHECK(argc==2);
    Meeting meeting;
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42)&&host.define_scene({100,SceneKind::surface,true}));
    CHECK(host.create_planet({7,42,1,true})&&host.place_planet(7,{1,0,0,0}));
    host.start_host(argv[1],nullptr,nullptr,2);
    std::array<InstanceBinding,2> bindings;
    for(uint64_t id:{1u,2u}){
        CHECK(host.create_instance(id,100)&&host.mount_instance(id,{1,7}));
        CHECK(host.create_player(id)&&host.create_character(id,nullptr,false)&&host.assign_character_owner(id,id));
        const auto b=host.attach_player(id,id,{1,id});
        CHECK(b);
        bindings[id-1]=*b;
        host.surface_scene(id).set_motion_provider(Meeting::move,Meeting::vertical,&meeting);
        CHECK(host.post_motion(*b,1,input::Move{{1,0,0},{},0,0,0,1,true}));
    }
    auto advance=[&]{
        const auto count=host.schedule_host();
        CHECK(host.collect_host(true).size()==count);
        return count;
    };
    CHECK(advance()==2);
    CHECK(!meeting.timed_out&&meeting.threads.size()==2&&!meeting.threads.contains(std::this_thread::get_id()));
    for(auto& b:bindings){
        auto& scene=host.surface_scene(b.address.instance_id);
        scene.set_motion_provider(nullptr,nullptr,nullptr);
        CHECK(scene.tick()==1&&scene.movement_ack(b.session)==1);
    }
    const auto avatar=host.character_entity(1);
    const auto drop=host.spawn_drop({1,1},{"nautilus_wood",1,SurfacePose{}});
    CHECK(drop);
    CHECK(host.instance_view(1).cells().find(drop)&&!host.instance_view(2).cells().find(drop));
    CHECK(host.instance_view(1).cells().find(avatar)&&!host.instance_view(2).cells().find(avatar));
    Gate gate;
    host.surface_scene(1).set_motion_provider(Gate::move,Meeting::vertical,&gate);
    CHECK(host.post_motion(bindings[0],2,input::Move{{1,0,0},{},0,0,0,2,true}));
    CHECK(host.schedule_host()==2);
    CHECK(gate.started.get_future().wait_for(std::chrono::seconds(3))==std::future_status::ready);
    CHECK(!host.move_drop(drop,{1,1},{1,2},SurfacePose{})&&!host.destroy_drop(drop,{1,1}));
    CHECK(host.entity(avatar)->instance_id==1&&host.entity(drop)->instance_id==1);
    CHECK(!host.deactivate_instance(1)&&!host.move_player(bindings[0],{1,2}));
    CHECK(!host.activate_instance({1,1})&&!host.set_instance_activity(1,InstanceActivity::always));
    CHECK(!host.post_motion(bindings[0],3,input::Move{{},{},0,0,0,3,true}));
    CHECK(rejects<std::logic_error>([&]{host.surface_scene(1);}));
    CHECK(rejects<std::logic_error>([&]{host.instance_view(1);}));
    CHECK(rejects<std::logic_error>([&]{host.save();}));
    for(unsigned n=0;n<32;++n){
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(host.instance_busy(2)){
            const auto done=host.collect_host();
            CHECK(done.empty()||(done.size()==1&&done.front()==2));
            CHECK(std::chrono::steady_clock::now()<deadline);
            std::this_thread::yield();
        }
        CHECK(host.instance_busy(1)&&host.surface_scene(2).tick()==n+2);
        CHECK(!host.move_player(bindings[1],{1,1}));
        if(!n)CHECK(host.organization_action(2,1,0,0)==NAUTILUS_OK);
        if(n<31)CHECK(host.schedule_host()==1);
    }
    gate.release.set_value();
    CHECK(host.collect_host(true)==std::vector<uint64_t>{1});
    CHECK(host.surface_scene(1).tick()==2&&host.surface_scene(1).movement_ack(bindings[0].session)==2);
    host.surface_scene(1).set_motion_provider(nullptr,nullptr,nullptr);
    // 多次让同一实例休眠、重建，并在两场景与单场景批次间切换。
    for(int i=0;i<4;++i){
        auto old=bindings.front();
        CHECK(host.post_motion(old,20,input::Move{{},{},0,0,0,20,true}));
        auto moved=host.move_player(old,{1,2});
        CHECK(moved&&advance());
        CHECK(host.entity(avatar)->instance_id==2&&host.character_entity(1)==avatar);
        CHECK(host.surface_scene(2).movement_ack(moved->session)==0);
        auto back=host.move_player(*moved,{1,1});
        CHECK(back&&back->generation!=old.generation);
        CHECK(host.entity(avatar)->instance_id==1&&host.character_entity(1)==avatar);
        CHECK(!host.post_motion(old,21,input::Move{{},{},0,0,0,21,true}));
        bindings[0]=*back;
        CHECK(host.post_motion(*back,1,input::Move{{},{},0,0,0,1,true}));
        CHECK(advance()&&host.surface_scene(1).movement_ack(back->session)==1);
    }
    for(auto& b:bindings)CHECK(host.disconnect_player(b));
    CHECK(!advance());

    // 第二个任务抛错时，第一个任务已经收取。重试只能发布健康实例一次。
    const auto healthy=host.attach_player(1,1,{1,1});
    const auto faulty=host.attach_player(2,2,{1,2});
    CHECK(healthy&&faulty);
    host.surface_scene(2).set_motion_provider(nullptr,invalid_vertical,nullptr);
    CHECK(host.dispatch_input(*faulty,1,input::Move{{},{},0,NAUTILUS_JUMP,0,0,false})==NAUTILUS_OK);
    CHECK(host.schedule_host()==2);
    CHECK(rejects<std::runtime_error>([&]{host.collect_host(true);}));
    CHECK(host.instance_busy(1)&&host.instance_busy(2));
    CHECK(host.collect_host()==std::vector<uint64_t>{1});
    CHECK(host.collect_host(true).empty()&&host.instance_busy(2));
    CHECK(!host.activate_instance({1,2})&&!host.move_player(*healthy,{1,2}));
    CHECK(rejects<std::logic_error>([&]{host.instance_view(2);}));
    CHECK(rejects<std::logic_error>([&]{host.save();}));
    CHECK(host.surface_scene(1).tick()==1&&advance()==1&&host.surface_scene(1).tick()==2);

    auto local=GameHost::create_local(argv[1],42,1,7,1);
    local->local_surface().set_motion_provider(nullptr,invalid_vertical,nullptr);
    CHECK(local->submit_input(0,0,0,NAUTILUS_JUMP)==NAUTILUS_OK);
    CHECK(rejects<std::runtime_error>([&]{local->update(simulation_step_ms);}));
    CHECK(rejects<std::logic_error>([&]{local->update(simulation_step_ms);}));
    CHECK(rejects<std::logic_error>([&]{local->save();}));
}
