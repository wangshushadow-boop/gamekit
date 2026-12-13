#include "nautilus/business/industry/environment.hpp"
#include "nautilus/ecs/systems/environment_system.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace nautilus;
using namespace nautilus::business::industry::environment;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

static bool near(double a,double b){return std::abs(a-b)<1e-8;}

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto climates=load_climates(argv[1]);
    const auto& forest=climates.at("forest");
    const SystemScheduler scheduler;
    EnvironmentSystem home(forest,42,1,scheduler),other(forest,42,2,scheduler);
    home.set_time(25);
    other.set_time(25);
    const auto day=other.frame().state.day_fraction;
    CHECK(home.frame().state.day_fraction!=day);
    home.set_time(125);
    CHECK(other.tick()==25&&other.frame().state.day_fraction==day);
    other.set_time(75);
    CHECK(other.frame().state.day_fraction!=day&&home.tick()==125);

    constexpr SurfaceRegion region{{0,1,0},9,.5,1.5};
    constexpr ExposureProfile profile{{0,30},{.25,.75},.5,.25,{0,100},75,1,-1};
    const auto visit=other.sample_environment(region,{25,75},profile);
    CHECK(visit&&visit->planet_id==2&&visit->weather.state.day_fraction==other.frame().state.day_fraction);
    CHECK(other.tick()==75&&home.tick()==125);
    const ClimateTemplate cold{180,-5,-5,{{NAUTILUS_SNOWFALL,1,5,5,0,1,2,true}}};
    WeatherSchedule planet(cold,42,9);
    auto sample=sample_environment(planet,region,{0,50},profile);
    CHECK(sample&&sample->planet_id==9&&sample->gravity_mps2.y==-9);
    CHECK(near(sample->temperature_exposure.below,5)&&near(sample->humidity_exposure.above,.25));
    CHECK(near(gamekit::growth::advance(2,sample->growth),2-2*.5*1.5*.5*.25));
    CHECK(sample->need==25&&animals_seek_shelter(sample->weather));
    CHECK(!sample_environment(planet,region,{50,49},profile));
    CHECK(!sample_environment(planet,{{},9},{0,1},profile));
    CHECK(!sample_environment(planet,{{0,1,0},-1},{0,1},profile));
    CHECK(!sample_environment(planet,{{0,1,0},1,0,std::numeric_limits<double>::infinity()},{0,1},profile));
    auto invalid=profile;
    invalid.need=101;
    CHECK(!sample_environment(planet,region,{1,1},invalid));
    invalid=profile;
    invalid.temperature_c={30,0};
    CHECK(!sample_environment(planet,region,{1,1},invalid));
    const auto zero=sample_environment(planet,{{1,0,0},0},{50,50},profile);
    CHECK(zero&&zero->gravity_mps2.x==0&&zero->growth.elapsed_s==0&&zero->need==75);
    CHECK(zero->temperature_exposure.below==0&&zero->humidity_exposure.above==0);
    CHECK(zero->weather.state.day_fraction==sample->weather.state.day_fraction);

    // 变更气候后，旧样本仍保留快照。跨昼夜与天气切换的整段累计等于分段推进。
    auto rejected=forest;
    rejected.weather.front().plant_growth_multiplier=-1;
    try{planet.apply_config(rejected);CHECK(false);}catch(const std::invalid_argument&){}
    CHECK(planet.at(50).state.temperature_c==-5);
    planet.apply_config(forest);
    CHECK(sample->weather.state.temperature_c==-5);
    const ExposureProfile crop{{15,22},{.4,.6},.2,.4,{0,100},50,1,-1};
    const auto all=sample_environment(planet,region,{0,9000},crop);
    const auto first=sample_environment(planet,region,{0,4132},crop);
    CHECK(all&&first&&all->temperature_exposure.above>0&&all->temperature_exposure.below>0);
    auto next=crop;
    next.need=first->need;
    const auto last=sample_environment(planet,region,{4132,9000},next);
    CHECK(last&&all->need==last->need);
    CHECK(near(all->temperature_exposure.above,first->temperature_exposure.above+last->temperature_exposure.above));
    CHECK(near(gamekit::growth::advance(1000,all->growth),
        gamekit::growth::advance(gamekit::growth::advance(1000,first->growth),last->growth)));
    WeatherFrame frame{};
    frame.state.day_fraction=.22;
    CHECK(!animals_seek_shelter(frame));
    frame.state.day_fraction=.79;
    CHECK(animals_seek_shelter(frame));
}
