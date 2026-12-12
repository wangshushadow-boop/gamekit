#include "gamekit/simulation/clock.hpp"
#include <string_view>
using namespace gamekit::simulation;
std::string_view workload(){return "clock_and_schedule";}
uint64_t run(uint32_t count){
    Clock clock(60,5);
    uint64_t tick=0,updates=0;
    for(uint32_t frame=0;frame<count;++frame){
        const auto steps=clock.accumulate(12+frame%11);
        for(uint32_t i=0;i<steps;++i){
            for(uint32_t id=0;id<64;++id)updates+=due(tick,id,60,17);
            ++tick;
        }
    }
    return updates;
}
