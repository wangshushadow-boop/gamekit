#include "gamekit/movement/controller.hpp"
#include <string_view>
using namespace gamekit::movement;
std::string_view workload(){return "jump_and_displacement";}
uint64_t run(uint32_t count){
    MotionBodyState body;
    body.support.launch_axis={0,1,0};
    JumpMotionState jump;
    double speed=0;
    uint64_t landings=0;
    for(uint32_t i=0;i<count;++i){
        if(body.pose.p.y<=0){
            jump.tick(true,.01*(1+i%50),.5);
            jump.command(body,JumpInput::release,true,.5,2,8);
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
