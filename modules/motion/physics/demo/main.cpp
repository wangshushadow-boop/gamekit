#include "gamekit/physics/physics.hpp"
#include <iostream>
int main(){
    using namespace gamekit::physics;
    auto world=make_world({16});
    const auto body=world->add_rigid_box({
        .pose={{},{0,1,0},{0,0,1}},
        .half_extent={.25,.25,.25},
        .motion=Motion::dynamic,
        .mass_kg=1,
        .friction=.3
    });
    world->set_velocity(body,{1,0,0});
    auto initial=world->capture();
    world->simulate(.02,2);
    const auto moved=world->body_state(body).position.x;
    if(!(moved>0)||!world->restore(*initial))return 1;
    std::cout<<"moved_m="<<moved<<" restored_m="<<world->body_state(body).position.x<<'\n';
    return world->body_state(body).position.x==0?0:1;
}
