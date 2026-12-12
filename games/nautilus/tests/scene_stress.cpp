#include "nautilus/game_host.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <unordered_set>
#include <sys/resource.h>

using namespace nautilus;
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("场景压力测试断言失败");}
struct Delay {
    unsigned ms=0;
    bool armed=false;
    size_t calls=0;
    static int32_t move(void* user,const gamekit_surface_motion_request* q,const double*,uint32_t,gamekit_surface_motion_result* out){
        auto& delay=*static_cast<Delay*>(user);
        if(delay.armed){
            delay.armed=false;
            ++delay.calls;
            std::this_thread::sleep_for(std::chrono::milliseconds(delay.ms));
        }
        std::memcpy(out->p,q->p,sizeof(out->p));std::memcpy(out->f,q->f,sizeof(out->f));out->blocked=1;
        return 0;
    }
    static int32_t vertical(void*,double h,double v,double,double,double out[2]){out[0]=h;out[1]=v;return 0;}
};
struct Scene {
    std::vector<InstanceBinding> players;
    Clock::time_point start;
    uint64_t sent=0,done=0;
};
}

int main(int argc,char** argv){
    if(argc!=8){std::cerr<<"scene_stress DATA SCENES PLAYERS_PER_SCENE STEPS WORKERS DELAY_MS JOLT\n";return 2;}
    const unsigned count=std::stoul(argv[2]),players=std::stoul(argv[3]),steps=std::stoul(argv[4]),workers=std::stoul(argv[5]);
    Delay delay{unsigned(std::stoul(argv[6]))};
    const bool jolt=std::stoul(argv[7])!=0;
    check(count>=2&&players&&steps&&workers&&!(jolt&&delay.ms));
    GameHost host(argv[1]);
    if(jolt)check(host.enable_native_physics()==NAUTILUS_OK);
    host.start_host(argv[1],nullptr,nullptr,workers);
    check(host.create_universe(1,42)&&host.define_scene({100,SceneKind::surface,true}));
    check(host.create_planet({7,42,NAUTILUS_FOREST,true})&&host.place_planet(7,{1,0,0,0}));
    std::vector<Scene> scenes(count+1);
    uint64_t actors=0;
    // 先挂载全部公共分线，再按正式入口分配玩家。不能预先按实例编号摆好负载。
    for(unsigned id=1;id<=count;++id)
        check(host.create_instance(id,100)&&host.mount_instance(id,{1,7}));
    for(uint64_t player=1;player<=uint64_t(count)*players;++player){
        check(host.create_player(player)&&host.create_character(player,nullptr,false)&&host.assign_character_owner(player,player));
        const auto target=host.destination(1,7,0,player).value();
        auto binding=host.attach_player(player,player,target).value();
        check(binding.address==target);
        scenes.at(target.instance_id).players.push_back(binding);
    }
    for(unsigned id=1;id<=count;++id){
        check(scenes[id].players.size()==players);
        actors+=host.surface_scene(id).actor_count();
    }
    auto verify_entities=[&]{
        std::unordered_set<EntityId> ids;
        for(unsigned owner=1;owner<=count;++owner){
            const auto& cells=host.instance_view(owner).cells();
            check(cells.size(Layer::actor)==host.surface_scene(owner).actor_count());
            auto verify=[&](EntityId id,EntityKind kind){
                auto entry=cells.find(id);
                check(entry&&entry->cell==cells.locate(entry->position));
                check(id&&ids.insert(id).second&&host.entity(id)==EntityRecord{kind,owner});
            };
            for(const auto& b:scenes[owner].players){
                const auto id=host.character_entity(b.character_id);
                verify(id,EntityKind::character);
                auto p=spatial_position(host.character_location(b.character_id)->placement);
                const auto offset=sub(cells.find(id)->position,p);
                check(dot(offset,offset)<1e-16);
            }
            const auto state=host.surface_scene(owner).capture_planet(0);
            check(state.spawns.size()+scenes[owner].players.size()==host.surface_scene(owner).actor_count());
            for(auto row:state.spawns)verify(row.id,row.kind);
            for(auto id:state.resource_ids)verify(id,EntityKind::resource);
            for(auto row:state.bushes)verify(row.id,EntityKind::bush);
        }
        return ids.size();
    };
    const auto entities=verify_entities();
    std::vector<Cell> previous(uint64_t(count)*players+1);
    for(unsigned id=1;id<=count;++id)for(const auto& b:scenes[id].players)
        previous.at(b.player_id)=host.instance_view(id).cells().find(host.character_entity(b.character_id)).value().cell;
    uint64_t crossings=0;
    if(delay.ms)host.surface_scene(1).set_motion_provider(Delay::move,Delay::vertical,&delay);
    std::cout<<"scenes="<<count<<" players="<<count*players<<" actors="<<actors<<" steps="<<steps
             <<" workers="<<workers<<" delay_ms="<<delay.ms<<" jolt="<<jolt<<std::endl;
    std::vector<double> times;
    uint64_t scheduled=0,completed=0,acks=0;
    auto collect=[&](bool wait){
        const auto ids=host.collect_host(wait);
        auto now=Clock::now();
        for(auto id:ids){
            auto& state=scenes.at(id);
            const auto& instance=host.surface_scene(id);
            check(++state.done==state.sent&&instance.tick()==state.done);
            if(!delay.ms||id!=1)times.push_back(std::chrono::duration<double,std::milli>(now-state.start).count());
            for(const auto& b:state.players){
                check(instance.movement_ack(b.session)==state.sent);
                const auto entry=instance.cells().find(host.character_entity(b.character_id)).value();
                const auto position=spatial_position(host.character_location(b.character_id).value().placement);
                const auto delta=sub(entry.position,position);
                check(entry.cell==instance.cells().locate(position)&&dot(delta,delta)<1e-16);
                auto& old=previous.at(b.player_id);
                if(entry.cell!=old){old=entry.cell;++crossings;}
                ++acks;
            }
        }
        completed+=ids.size();
    };
    auto begin=Clock::now();
    for(unsigned pulse=0;pulse<steps;++pulse){
        const auto deadline=begin+20ms*(pulse+1);
        collect(false);
        for(unsigned id=1;id<=count;++id){
            if(host.instance_busy(id))continue;
            auto& scene=scenes[id];
            if(id==1)delay.armed=true;
            scene.start=Clock::now();
            ++scene.sent;
            for(const auto& b:scene.players)
                check(host.post_motion(b,scene.sent,input::Move{{1,0,0},{},0,0,0,scene.sent,true}));
        }
        scheduled+=host.schedule_host();
        while(Clock::now()<deadline){
            collect(false);
            if(host.idle()){std::this_thread::sleep_until(deadline);break;}
            std::this_thread::sleep_until(std::min(deadline,Clock::now()+500us));
        }
    }
    collect(true);
    check(scheduled==completed&&acks==completed*players&&host.idle()&&!times.empty());
    std::sort(times.begin(),times.end());
    const auto seconds=std::chrono::duration<double>(Clock::now()-begin).count();
    check(entities==verify_entities());
    const auto healthy=count-unsigned(delay.ms!=0);
    auto min_ticks=steps;
    for(unsigned i=1+(delay.ms!=0);i<=count;++i)min_ticks=std::min(min_ticks,unsigned(scenes[i].done));
    rusage usage{};getrusage(RUSAGE_SELF,&usage);
    std::cout<<"seconds="<<seconds<<" completed="<<completed<<" verified_acks="<<acks
             <<" cell_crossings="<<crossings<<" verified_entities="<<entities<<" healthy_completed="<<times.size()<<"/"<<uint64_t(healthy)*steps<<" healthy_min_ticks="<<min_ticks
             <<" p50_ms="<<times[times.size()/2]<<" p95_ms="<<times[times.size()*95/100]<<" p99_ms="<<times[times.size()*99/100]
             <<" max_ms="<<times.back()<<" injected="<<delay.calls<<" peak_rss_kib="<<usage.ru_maxrss<<std::endl;
    if(delay.ms)check(delay.calls&&min_ticks>scenes[1].done);
    // 单独验收迁移，不计入固定步耗时。每个角色换线再返回，检查旧绑定失效与单一格归属。
    uint64_t migrations=0;
    if(!delay.ms&&players>1){
        for(unsigned owner=1;owner<=count;++owner)for(auto& b:scenes[owner].players){
            const auto entity=host.character_entity(b.character_id);
            for(auto target:{owner%count+1,owner}){
                const auto old=b;
                b=host.move_player(old.player_id,{1,target}).value();
                check(!host.instance_view(old.address.instance_id).cells().find(entity));
                check(host.instance_view(target).cells().find(entity).has_value());
                check(host.entity(entity)->instance_id==target&&!host.post_motion(old,steps+1,input::Move{}));
                ++migrations;
            }
        }
        check(verify_entities()==entities);
    }
    std::cout<<"verified_migrations="<<migrations<<std::endl;
}
