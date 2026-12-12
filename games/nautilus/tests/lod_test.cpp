#include "local_game.hpp"
#include <cstdlib>
#include <iostream>
#include <numeric>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    auto cfg=load_lod_config(root/"templates/lod.yaml");
    SignificanceSystem system(cfg);
    const Vec3 p=Pose{}.p;
    constexpr double radius=256;
    auto classify=[&](double m,uint8_t previous,bool force=false,double critical=0){
        return system.classify(angular(p,place(m,0,radius).p)*radius,system.thresholds(critical),previous,force);
    };
    CHECK(classify(10,2)==0);
    CHECK(classify(cfg.near_m+cfg.hysteresis_m*.5,0)==0);
    CHECK(classify(cfg.near_m+cfg.hysteresis_m*.5,1)==1);
    CHECK(classify(cfg.far_m+cfg.hysteresis_m*.5,1)==1);
    CHECK(classify(cfg.far_m+cfg.hysteresis_m+1,1)==2);
    CHECK(classify(150,2,true)==0);
    CHECK(classify(80,2,false,100)==0);
    cfg.enabled=false;
    CHECK(SignificanceSystem(cfg).classify(150,system.thresholds(0),2,false)==0);
    // 数量预算不足时允许最长延迟强制执行；关键更新不经过该预算。
    gamekit::simulation::BudgetManager budget;budget.begin(1,0);
    CHECK(budget.admit(false));CHECK(!budget.admit(false));CHECK(budget.admit(true));
    LocalGame game(root,42);
    game->set_profiling(true);
    game.update(20);
    auto lod=game->lod_state();
    CHECK(std::accumulate(std::begin(lod.counts),std::end(lod.counts),0u)==game->actor_count()-1);
    CHECK(lod.counts[2]>0);
    const auto actors=game->snapshot().actors;
    size_t far=1;double far_distance=0;
    for(size_t i=1;i<actors.size();++i){
        const auto d=angular(actors[0].p,actors[i].p)*radius;
        if(d>far_distance){far=i;far_distance=d;}
    }
    CHECK(far_distance>cfg.far_m+cfg.hysteresis_m);
    const auto previous=lod.counts[0];
    game->set_focus_actor(actors[far].id);game.update(20);
    CHECK(game->lod_state().counts[0]>previous);
    game->set_focus_actor(0);
    uint64_t updates=0;
    for(int i=0;i<25;++i){game.update(20);updates+=game->lod_state().far_updates;}
    CHECK(updates>0);
    return 0;
}
