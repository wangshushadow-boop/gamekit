#include "local_game.hpp"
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
#include <array>
#include <unordered_set>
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
// 武装角色压力场景：原生参考碰撞，无引擎渲染；与原野生动物基准分开报告。
static void benchmark_combatants(const fs::path& root){
    const auto fixture=root/"weapon_p6_battle_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);
    fs::copy(root/"config",fixture/"config",fs::copy_options::recursive);
    fs::copy_file(root/"combat.yaml",fixture/"combat.yaml");
    auto world=read(root/world_config_path);
    field(world,"wild_rabbits","0");field(world,"wild_beasts","0");
    write(fixture/world_config_path,world);
    std::cout<<"armed_npc,mean_ms,p95_ms,p99_ms,active_peak,npc_impacts,blocked_impacts,action_ms,movement_ms,combat_ms,npc_ms,world_ms,spatial_ms\n";
    for(int count:{10,50,100}){
        std::string scenario="schema_version: 1\nactors:\n";
        // 两阵营交错出生；混合近战、防御、投射与备用装备，不用测试专属战斗逻辑。
        const int side=static_cast<int>(std::ceil(std::sqrt(count)));
        for(int i=0;i<count;++i){
            // 定点密集场景位于 12m 出生区内，避免外围安全出生的 3m 间距规则重排或跳过角色。
            const double x=(i%side-(side-1)*.5)*1.8,z=(i/side-(side-1)*.5)*1.8;
            const std::string faction=(i%side+i/side)%2?"raiders":"settlers";
            const std::string gear=i%3==0?"nautilus_axe":i%3==1?"nautilus_sword, nautilus_shield":"nautilus_bow";
            scenario+="  - {x_m: "+std::to_string(x)+", z_m: "+std::to_string(z)+", faction: "+faction+
                ", gear: ["+gear+"], spares: ["+(i%3==2?"nautilus_sword":"nautilus_bow")+"]}\n";
        }
        write(fixture/"config/world/spawns.yaml",scenario);
        LocalGame game(fixture,42);
        if(game->combat_actor_count()!=uint32_t(count+1))throw std::runtime_error("armed actor count");
        // 隔离地图遮挡的差异，仅用于可重复压力场景；仍使用实际位移和角色能力/伤害执行。
        game.set_spatial_query({[](void*,const double*,const double*,uint32_t,double,double,int32_t)->int32_t{return 0;},nullptr});
        game->set_profiling(true);
        std::vector<double> samples;std::vector<nautilus_actor_combat_frame> rows(count+1);
        std::array<nautilus_impact,256> impacts{};uint64_t hits=0,blocks=0,peak=0;
        double phase[6]{};
        for(int i=0;i<250;++i){
            const auto begin=std::chrono::steady_clock::now();
            if(game.update(20)!=1)throw std::runtime_error("combat fixed step");
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            game->read_combat_actors(rows);
            std::unordered_set<uint64_t> npc_ids;uint64_t active=0;
            for(size_t k=1;k<rows.size();++k){
                npc_ids.insert(rows[k].id);if(rows[k].stage>0||rows[k].stance==NAUTILUS_GUARD)++active;
            }
            const auto n=game->read_impacts(impacts);
            // 首 50 步预热；只在后 200 步统计性能和事件。
            if(i<50)continue;
            samples.push_back(ms);peak=std::max(peak,active);
            for(uint32_t k=0;k<n;++k)if(npc_ids.contains(impacts[k].attacker_id)&&npc_ids.contains(impacts[k].target_id)){
                ++hits;if(impacts[k].flags&NAUTILUS_IMPACT_BLOCKED)++blocks;
            }
            const auto profile=game->performance();for(int k=0;k<6;++k)phase[k]+=profile.phase_ms[k];
        }
        std::sort(samples.begin(),samples.end());
        std::cout<<count<<','<<std::accumulate(samples.begin(),samples.end(),0.)/samples.size()<<','<<percentile(samples,.95)<<','<<percentile(samples,.99)<<','<<peak<<','<<hits<<','<<blocks;
        for(double ms:phase)std::cout<<','<<ms/samples.size();
        std::cout<<std::endl;
        if(!peak||!hits)throw std::runtime_error("armed battle benchmark produced no combat impacts");
    }
    fs::remove_all(fixture);
}
int main(int argc,char** argv){
    if(argc!=2&&argc!=3)return 2;
    if(argc==3&&std::string_view(argv[2])=="--combatants"){benchmark_combatants(fs::path(argv[1]));return 0;}
    const bool stress=argc==3&&std::string_view(argv[2])=="--stress";
    if(argc==3&&!stress)return 2;
    const fs::path root(argv[1]),fixture=root/"p5_benchmark_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);
    fs::copy(root/"config",fixture/"config",fs::copy_options::recursive);
    fs::copy_file(root/"combat.yaml",fixture/"combat.yaml");
    // 动物压力测试与武装角色压力测试分离，不能继承产品的随机人形敌人。
    write(fixture/"config/world/spawns.yaml","schema_version: 1\nactors: []\n");
    std::cout<<"npc,mode,mean_ms,p95_ms,p99_ms,queries,candidates,full_candidates,decisions,perceptions,rebuilds,action_ms,movement_ms,combat_ms,npc_ms,world_ms,spatial_ms,lod0,lod1,lod2,far_updates,far_deferred\n";
    const std::vector<int> counts=stress?std::vector<int>{100,500,1000,2000}:std::vector<int>{10,50,100,500};
    for(int count:counts){
        auto world=read(root/world_config_path);
        // 三只初始 NPC 已存在；保持同一 Seed、地图及两类动物比例。
        field(world,"wild_rabbits",std::to_string((count-3)/2));
        field(world,"wild_beasts",std::to_string(count-3-(count-3)/2));
        write(fixture/world_config_path,world);
        for(int mode:{0,1,2}){
            auto performance=read(root/"config/runtime/performance.yaml");
            if(mode==0)for(auto key:{"spatial_index","staggered_ai","dirty_obstacles","cache_weather","active_cooldowns"})field(performance,key,"false");
            write(fixture/"config/runtime/performance.yaml",performance);
            auto lod=read(root/"config/runtime/lod.yaml");
            const auto pos=lod.find("  enabled: true");
            if(pos==std::string::npos)throw std::runtime_error("simulation LOD flag");
            if(mode!=2)lod.replace(pos,15,"  enabled: false");
            const auto budget=lod.find("  budget_ms: 0.5");
            if(budget!=std::string::npos)lod.replace(budget,16,"  budget_ms: 0");
            write(fixture/"config/runtime/lod.yaml",lod);
            LocalGame game(fixture,42);
            if(game->actor_count()!=size_t(count+1))
                throw std::runtime_error("actor count: expected "+std::to_string(count+1)+", actual "+std::to_string(game->actor_count()));
            for(uint64_t tick=0;tick<180*50;tick+=50){game.set_time(tick);if(game->home_state().day_fraction>.3&&game->home_state().day_fraction<.7)break;}
            // 记录一段有玩家移动的固定步；不把稀疏星球 NPC 称作密集战斗。
            if(stress)game->submit_input(1,0,0,0);
            for(int i=0;i<50;++i)game.update(20);
            game->set_profiling(true);
            std::vector<double> samples;
            uint64_t queries=0,candidates=0,full=0,decisions=0,perceptions=0,rebuilds=0,far_updates=0,far_deferred=0;
            double phase[6]{};
            for(int i=0;i<150;++i){
                const auto start=std::chrono::steady_clock::now();game.update(20);
                samples.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                const auto p=game->performance();
                const auto lod_state=game->lod_state();far_updates+=lod_state.far_updates;far_deferred+=lod_state.far_deferred;
                queries+=p.spatial_queries;candidates+=p.spatial_candidates;full+=p.spatial_full_candidates;
                decisions+=p.ai_decisions;perceptions+=p.ai_perceptions;rebuilds+=p.obstacle_rebuilds;
                for(int j=0;j<6;++j)phase[j]+=p.phase_ms[j];
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<count<<','<<(mode==0?"reference":mode==1?"p5":"p6")<<','<<std::accumulate(samples.begin(),samples.end(),0.)/samples.size()<<','
                <<percentile(samples,.95)<<','<<percentile(samples,.99)<<','<<queries<<','<<candidates<<','<<full<<','<<decisions<<','<<perceptions<<','<<rebuilds;
            for(double ms:phase)std::cout<<','<<ms/samples.size();
            const auto last=game->lod_state();for(auto n:last.counts)std::cout<<','<<n;
            std::cout<<','<<far_updates<<','<<far_deferred<<std::endl;
        }
    }
    fs::remove_all(fixture);
}
