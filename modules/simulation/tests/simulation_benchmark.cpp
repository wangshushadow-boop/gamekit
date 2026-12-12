#include "gamekit/simulation/clock.hpp"
#include "gamekit/simulation/scheduler.hpp"
#include <iostream>
#include <chrono>
using namespace gamekit::simulation;
uint64_t run(uint32_t count){
    Clock clock(60,5);
    uint64_t tick=0,updates=0;
    for(uint32_t frame=0;frame<count;++frame){
        const auto steps=clock.advance(12+frame%11).steps;
        for(uint32_t i=0;i<steps;++i){
            for(uint32_t id=0;id<64;++id)updates+=due(tick,id,60,17);
            ++tick;
        }
    }
    return updates;
}
int main(){
    constexpr uint32_t count=100000;
    const auto start=std::chrono::steady_clock::now();
    const auto checksum=run(count);
    const auto elapsed=std::chrono::steady_clock::now()-start;
    std::cout<<"clock_and_schedule iterations="<<count<<" ms="<<std::chrono::duration<double,std::milli>(elapsed).count()
             <<" checksum="<<checksum<<'\n';
    return checksum?0:1;
}
