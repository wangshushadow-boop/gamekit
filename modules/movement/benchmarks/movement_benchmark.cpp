#include "gamekit/movement/controller.hpp"
#include <iostream>
#include <chrono>
using namespace gamekit::movement;
uint64_t run(uint32_t count){
    MotionBodyState body;
    body.support.launch_axis={0,1,0};
    double speed=0;
    uint64_t landings=0;
    for(uint32_t i=0;i<count;++i){
        if(body.pose.p.y<=0){
            body.request_launch(2.+6.*curve_progress(Curve::smooth,.01*(1+i%50),.5,{}));
            speed=body.requested_launch_velocity.value().y;
            body.requested_launch_velocity.reset();
            ++landings;
        }
        const auto next=vertical_step(body.pose.p.y,speed,9.81,.02);
        body.pose.p=translate(body.pose.p,{1,0,0},.02);
        body.pose.p.y=std::max(0.,next.height);
        speed=next.speed;
    }
    return landings+static_cast<uint64_t>(body.pose.p.x);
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
