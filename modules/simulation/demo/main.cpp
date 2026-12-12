#include "gamekit/simulation/budget.hpp"
#include "gamekit/simulation/clock.hpp"
#include "gamekit/simulation/scheduler.hpp"
#include <iostream>

int main(){
    using namespace gamekit::simulation;
    constexpr uint32_t hz=50;
    Clock clock(hz,4);
    clock.advance(15);
    const auto saved=clock.capture();
    clock.reset();
    if(!clock.restore(saved))return 1;

    uint64_t tick=0;
    const auto frame=clock.advance(5);
    for(uint32_t i=0;i<frame.steps;++i,++tick){
        Budget budget(2,0);
        for(uint64_t id=0;id<15;++id){
            if(due(tick,id,hz,10)&&budget.admit(0,false))
                std::cout<<"tick="<<tick<<" id="<<id<<'\n';
        }
    }
    return tick==1?0:1;
}
