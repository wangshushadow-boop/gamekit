#include "gamekit/simulation/clock.hpp"
#include <iostream>
using namespace gamekit::simulation;
int main(){
    Clock clock(50,4);
    if(clock.accumulate(15)!=0)return 1;
    const auto saved=clock.capture();
    clock.reset();
    if(!clock.restore(saved))return 2;
    const auto steps=clock.accumulate(5);
    std::cout<<"steps="<<steps<<'\n';
    return steps==1?0:3;
}
