#include "gamekit/movement/curve.hpp"
#include "gamekit/movement/motion.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
using namespace gamekit::movement;

uint64_t run(uint32_t count){
    Vec3 position{0,1,0},velocity{1,0,0};
    uint64_t launches=0;
    for(uint32_t i=0;i<count;++i){
        if(position.y<=0){
            velocity.y=2.+6.*curve_progress(Curve::smooth,.01*(1+i%50),.5);
            ++launches;
        }
        const auto step=integrate(velocity,{0,-9.81,0},.02);
        position=gamekit::math::add(position,step.delta);
        position.y=std::max(0.,position.y);
        velocity=step.velocity;
    }
    return launches+static_cast<uint64_t>(position.x);
}
int main(){
    constexpr uint32_t count=100000;
    const auto start=std::chrono::steady_clock::now();
    const auto checksum=run(count);
    const auto elapsed=std::chrono::steady_clock::now()-start;
    std::cout<<"jump_and_displacement iterations="<<count<<" ms="<<std::chrono::duration<double,std::milli>(elapsed).count()
             <<" checksum="<<checksum<<'\n';
    return checksum?0:1;
}
