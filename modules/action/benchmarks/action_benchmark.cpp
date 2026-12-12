#include "gamekit/action/action_controller.hpp"
#include <chrono>
#include <iostream>
#include <vector>
using namespace gamekit::action;
int main(){
    std::vector<Groups<uint32_t,2>> actors(10000);
    for(auto& a:actors)if(!a.exclude(0,1))return 1;
    auto start=std::chrono::steady_clock::now();
    uint64_t completed=0;
    for(unsigned n=0;n<100;++n)for(auto& a:actors){
        auto& c=a.channel(0);
        if(!a.start(0,1,.1,{},0)||a.start(1,2,.1,{},0)||!c.buffer.offer(n,1))return 1;
        for(int j=0;j<5;++j)c.timeline.advance(.02);
        if(!c.timeline.finish()||c.buffer.take()!=n)return 1;
        ++completed;
    }
    std::cout<<"actions="<<completed<<" ms="<<std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-start).count()<<'\n';
}
