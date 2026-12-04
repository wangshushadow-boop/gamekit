#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>
using namespace nautilus;
namespace fs=std::filesystem;
static std::string read(const fs::path& p){
    std::ifstream in(p);if(!in)throw std::runtime_error("read "+p.string());
    return {std::istreambuf_iterator<char>(in),{}};
}
static void field(std::string& yaml,const std::string& key,const std::string& value){
    const auto pos=yaml.find("\n"+key+":");
    if(pos==std::string::npos)throw std::runtime_error(key);
    const auto end=yaml.find('\n',pos+1);
    yaml.replace(pos+1,end-pos-1,key+": "+value);
}
static void write(const fs::path& path,const std::string& value){std::ofstream out(path);out<<value;if(!out)throw std::runtime_error(path.string());}
static double percentile(const std::vector<double>& samples,double q){
    return samples[std::min(samples.size()-1,size_t(std::ceil(samples.size()*q))-1)];
}
int main(int argc,char** argv){
    if(argc!=2&&argc!=3)return 2;
    const bool stress=argc==3&&std::string_view(argv[2])=="--stress";
    if(argc==3&&!stress)return 2;
    const fs::path root(argv[1]),fixture=root/"p5_benchmark_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);
    fs::copy(root/"templates",fixture/"templates",fs::copy_options::recursive);
    fs::copy_file(root/"combat.yaml",fixture/"combat.yaml");
    std::cout<<"npc,mode,mean_ms,p95_ms,p99_ms,queries,candidates,full_candidates,decisions,perceptions,rebuilds,action_ms,movement_ms,combat_ms,npc_ms,world_ms,spatial_ms,lod0,lod1,lod2,far_updates,far_deferred\n";
    const std::vector<int> counts=stress?std::vector<int>{100,500,1000,2000}:std::vector<int>{10,50,100,500};
    for(int count:counts){
        auto world=read(root/"world.yaml");
        // 三只初始 NPC 已存在；保持同一 Seed、地图及两类动物比例。
        field(world,"wild_rabbits",std::to_string((count-3)/2));
        field(world,"wild_beasts",std::to_string(count-3-(count-3)/2));
        write(fixture/"world.yaml",world);
        for(int mode:{0,1,2}){
            auto performance=read(root/"templates/performance.yaml");
            if(mode==0)for(auto key:{"spatial_index","staggered_ai","dirty_obstacles","cache_weather","active_cooldowns"})field(performance,key,"false");
            write(fixture/"templates/performance.yaml",performance);
            auto lod=read(root/"templates/lod.yaml");
            const auto pos=lod.find("  enabled: true");
            if(pos==std::string::npos)throw std::runtime_error("simulation LOD flag");
            if(mode!=2)lod.replace(pos,15,"  enabled: false");
            const auto budget=lod.find("  budget_ms: 0.5");
            if(budget!=std::string::npos)lod.replace(budget,16,"  budget_ms: 0");
            write(fixture/"templates/lod.yaml",lod);
            Game game(fixture,42);
            if(game.actor_count()!=size_t(count+1))throw std::runtime_error("actor count");
            for(uint64_t tick=0;tick<180*50;tick+=50){game.set_time(tick);if(game.home_state().day_fraction>.3&&game.home_state().day_fraction<.7)break;}
            // 记录一段有玩家移动的固定步；不把稀疏星球 NPC 称作密集战斗。
            if(stress)game.submit_input(1,0,0,0);
            for(int i=0;i<50;++i)game.update(20);
            game.set_profiling(true);
            std::vector<double> samples;
            uint64_t queries=0,candidates=0,full=0,decisions=0,perceptions=0,rebuilds=0,far_updates=0,far_deferred=0;
            double phase[6]{};
            for(int i=0;i<150;++i){
                const auto start=std::chrono::steady_clock::now();game.update(20);
                samples.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                const auto p=game.performance();
                const auto lod_state=game.lod_state();far_updates+=lod_state.far_updates;far_deferred+=lod_state.far_deferred;
                queries+=p.spatial_queries;candidates+=p.spatial_candidates;full+=p.spatial_full_candidates;
                decisions+=p.ai_decisions;perceptions+=p.ai_perceptions;rebuilds+=p.obstacle_rebuilds;
                for(int j=0;j<6;++j)phase[j]+=p.phase_ms[j];
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<count<<','<<(mode==0?"reference":mode==1?"p5":"p6")<<','<<std::accumulate(samples.begin(),samples.end(),0.)/samples.size()<<','
                <<percentile(samples,.95)<<','<<percentile(samples,.99)<<','<<queries<<','<<candidates<<','<<full<<','<<decisions<<','<<perceptions<<','<<rebuilds;
            for(double ms:phase)std::cout<<','<<ms/samples.size();
            const auto last=game.lod_state();for(auto n:last.counts)std::cout<<','<<n;
            std::cout<<','<<far_updates<<','<<far_deferred<<std::endl;
        }
    }
    fs::remove_all(fixture);
}
