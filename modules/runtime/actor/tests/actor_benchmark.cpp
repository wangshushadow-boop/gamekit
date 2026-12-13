#include "gamekit/actor/registry.hpp"
#include <iostream>
#include <chrono>
using namespace gamekit::actor;
uint64_t run(uint32_t count){
    Registry<> units;
    for(uint32_t i=1;i<=count;++i)if(!units.append(Runtime{i}))return 0;
    uint64_t sum=0;
    for(uint32_t i=count;i>0;--i)sum+=units.index_of(i).value();
    return sum;
}
int main(){
    constexpr uint32_t count=100000;
    const auto start=std::chrono::steady_clock::now();
    const auto checksum=run(count);
    const auto elapsed=std::chrono::steady_clock::now()-start;
    std::cout<<"register_and_lookup iterations="<<count<<" ms="<<std::chrono::duration<double,std::milli>(elapsed).count()
             <<" checksum="<<checksum<<'\n';
    return checksum?0:1;
}
