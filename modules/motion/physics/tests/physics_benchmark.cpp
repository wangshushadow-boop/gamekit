#include "gamekit/physics/physics.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>
using namespace gamekit::physics;
int main(){
    constexpr unsigned count=1024,steps=500;
    auto world=make_world({count+16});
    std::vector<BodyHandle> ids;
    ids.reserve(count);
    for(unsigned i=0;i<count;++i){
        const auto id=world->add_rigid_box({
            .pose={{0.,double(i%32),double(i/32)},{0,1,0},{0,0,1}},
            .half_extent={.2,.2,.2},.motion=Motion::dynamic,.mass_kg=1,.friction=.4
        });
        ids.push_back(id);
        world->set_velocity(id,{1,0,0});
    }
    world->optimize();
    const auto saved=world->capture();
    const auto start=std::chrono::steady_clock::now();
    for(unsigned n=0;n<steps;++n)world->simulate(.02,2);
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start);
    const auto x=world->body_state(ids.front()).position.x;
    for(auto id:ids)if(!std::isfinite(x)||x<=0||std::abs(world->body_state(id).position.x-x)>1e-5)return 1;
    if(!world->restore(*saved))return 1;
    for(auto id:ids)if(world->body_state(id).position.x!=0)return 1;
    std::cout<<"bodies="<<count<<" steps="<<steps<<" x="<<x<<" ms="<<elapsed.count()<<'\n';
}
