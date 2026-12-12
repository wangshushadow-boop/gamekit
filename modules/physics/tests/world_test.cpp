#include "gamekit/physics/world.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace gamekit::physics;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<" "<<#x<<'\n';return 1;}}while(false)
template<class F> bool rejects(F fn){
    try{fn();}catch(const std::invalid_argument&){return true;}
    return false;
}
int main(){
    CHECK(rejects([]{make_world({0});}));
    CHECK(rejects([]{make_world({32,-1});}));
    auto a=make_world({32}),b=make_world({32});
    const Vector up{0,1,0},forward{0,0,1};
    const auto create=[&](World& w){
        w.add_box({0,-.5,0},up,{10,.5,10});
        return w.add_rigid_box({0,2,0},up,forward,{.5,.5,.5},Motion::dynamic,1,.5);
    };
    const auto id=create(*a),other=create(*b);
    const auto actor=a->add_rigid_character({2,1,0},up,.3,1.8,.4);
    a->set_velocity(id,{1,0,0});
    a->set_velocity(actor,{0,-3,0});
    for(int i=0;i<5;++i)a->simulate(.02,2);
    auto before=a->body_state(id);
    auto saved=a->capture();
    Support initial{};
    const auto supported=a->support(actor,initial);
    CHECK(supported);
    CHECK(!b->restore(*saved)&&b->body_state(other).position.x==0);
    for(int i=0;i<10;++i)a->simulate(.02,2);
    auto after=a->body_state(id);
    CHECK(after.position.x>before.position.x);
    a->set_character_up(actor,{1,0,0});
    a->set_velocity(id,{5,1,0});
    CHECK(a->restore(*saved));
    Support recovered{};
    CHECK(a->support(actor,recovered)==supported&&recovered.body==initial.body);
    CHECK(a->body_state(id).position.x==before.position.x&&a->body_state(id).velocity.x==before.velocity.x);
    for(int i=0;i<10;++i)a->simulate(.02,2);
    CHECK(std::abs(a->body_state(id).position.x-after.position.x)<1e-6);
    CHECK(a->restore(*saved));
    CHECK(rejects([&]{a->simulate(0,1);}));
    CHECK(rejects([&]{a->simulate(.02,0);}));
    CHECK(rejects([&]{a->add_cylinder({},{},1,1);}));
    CHECK(rejects([&]{a->set_velocity(id,{NAN,0,0});}));
    CHECK(rejects([&]{a->support(id,recovered);}));
    CHECK(rejects([&]{a->body_state(UINT32_MAX);}));
    CHECK(rejects([&]{a->set_character_up(id,up);}));
    CHECK(rejects([&]{a->move_kinematic(id,{},up,forward,.02);}));
    a->remove(actor);
    CHECK(!a->restore(*saved)&&rejects([&]{a->remove(actor);}));
    a->remove(id);
    CHECK(rejects([&]{a->body_state(id);}));
}
