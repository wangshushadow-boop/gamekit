#include "local_game.hpp"
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto config=load_performance_config(root/"templates/performance.yaml");
    SystemScheduler scheduler(config);
    for(uint64_t id=1;id<=50;++id){
        int decisions=0,perceptions=0;
        for(uint64_t tick=1;tick<=50;++tick){decisions+=scheduler.decision(tick,id);perceptions+=scheduler.perception(tick,id);}
        CHECK(decisions==int(config.decision_hz)&&perceptions==int(config.perception_hz));
    }
    for(uint64_t tick=1;tick<=50;++tick){
        int decisions=0;
        for(uint64_t id=1;id<=50;++id)decisions+=scheduler.decision(tick,id);
        CHECK(decisions==int(config.decision_hz));
    }
    gamekit::simulation::Clock clock(simulation_hz,catch_up_steps);
    CHECK(clock.accumulate(7)==0&&clock.backlog()==7);
    CHECK(clock.accumulate(1000)==10&&clock.dropped()==807&&clock.backlog()==0);
    const auto climate=load_planet_climate(root,NAUTILUS_FOREST);
    WeatherSchedule schedule(climate,42,1);
    for(uint64_t t=0;t<500000;t+=997){
        const auto a=schedule.at(t),b=weather_at(climate,42,1,t);
        CHECK(a.state.type==b.state.type&&a.state.day_fraction==b.state.day_fraction&&a.plant_growth_multiplier==b.plant_growth_multiplier);
    }
    LocalGame game(root,42);
    game->set_profiling(true);
    game.update(20);
    const auto p=game->performance();
    CHECK(p.steps==1&&p.spatial_queries>0&&p.spatial_candidates<=p.spatial_full_candidates);
    CHECK(p.obstacle_rebuilds==0);
    game.update(1000);
    CHECK(game->performance().steps==10&&game->performance().dropped_ms==800);
    return 0;
}
