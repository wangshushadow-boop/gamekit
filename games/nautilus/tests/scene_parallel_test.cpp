#include "nautilus/game_host.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <set>

using namespace nautilus;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

namespace {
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
void check_executor(){
    SceneExecutor pool(3);
    std::array<std::atomic<unsigned>,19> calls{};
    for(unsigned round=1;round<=100;++round){
        bool caught=false;
        try{
            pool.run(calls.size(),[&](size_t i){
                ++calls[i];
                if(round==51&&i==3)throw std::runtime_error("测试任务异常");
            });
        }catch(const std::runtime_error&){caught=true;}
        CHECK(caught==(round==51));
        for(const auto& count:calls)CHECK(count==round);
    }
    pool.run(0,[](size_t){CHECK(false);});
}
}
int main(int argc,char** argv){
    CHECK(argc==2);
    check_executor();
    Meeting meeting;
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42));
    CHECK(host.create_planet({7,42,NAUTILUS_FOREST})&&host.place_planet(7,{1,0,0,0}));
    host.start_host(argv[1],nullptr,nullptr,2);
    std::array<SceneBinding,2> bindings;
    for(uint64_t id:{1u,2u}){
        CHECK(host.create_scene({id})&&host.mount_scene(id,{1,7}));
        CHECK(host.create_player(id)&&host.create_character(id,nullptr,false)&&host.assign_character_owner(id,id));
        const auto b=host.attach_player(id,id,{1,id});
        CHECK(b);
        bindings[id-1]=*b;
        host.surface_scene(id).set_motion_provider(Meeting::move,Meeting::vertical,&meeting);
        CHECK(host.post_motion(*b,1,input::Move{{1,0,0},{},0,0,0,1,true}));
    }
    CHECK(host.step_host());
    CHECK(!meeting.timed_out&&meeting.threads.size()==2&&!meeting.threads.contains(std::this_thread::get_id()));
    for(auto& b:bindings){
        auto& scene=host.surface_scene(b.address.scene_id);
        scene.set_motion_provider(nullptr,nullptr,nullptr);
        CHECK(scene.tick()==1&&scene.movement_ack(b.session)==1);
    }
    // 多次让同一实例休眠、重建，并在两场景与单场景批次间切换。
    for(int i=0;i<4;++i){
        auto old=bindings.front();
        CHECK(host.post_motion(old,20,input::Move{{},{},0,0,0,20,true}));
        auto moved=host.move_player(1,{1,2});
        CHECK(moved&&host.step_host());
        CHECK(host.surface_scene(2).movement_ack(moved->session)==0);
        auto back=host.move_player(1,{1,1});
        CHECK(back&&back->generation!=old.generation);
        CHECK(!host.post_motion(old,21,input::Move{{},{},0,0,0,21,true}));
        bindings[0]=*back;
        CHECK(host.post_motion(*back,1,input::Move{{},{},0,0,0,1,true}));
        CHECK(host.step_host()&&host.surface_scene(1).movement_ack(back->session)==1);
    }
    for(auto& b:bindings)host.disconnect_player(b.player_id);
    CHECK(!host.step_host());
}
