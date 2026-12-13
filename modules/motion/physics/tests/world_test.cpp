#include "gamekit/physics/physics.hpp"
#include <cmath>
#include <iostream>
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
        w.add_box({{0,-.5,0},up,{10,.5,10}});
        return w.add_rigid_box({.pose={{0,2,0},up,forward},.half_extent={.5,.5,.5},
                                .motion=Motion::dynamic,.mass_kg=1,.friction=.5});
    };
    const auto id=create(*a),other=create(*b);
    // 宿主仅对合加速度积分一次，角色扫掠不再附加重力。
    const GravityField fields[] = {{UniformGravity{{0,-8,0}}}, {UniformGravity{{0,-2,0}}}};
    const Vector foot{0,4,0};
    const auto gravity=sample_gravity(foot,fields);
    const auto falling=b->move_character({foot,up,{.3,1.8},{0,gravity.y*.1,0},.1,false});
    CHECK(!falling.grounded&&std::abs(falling.foot.y-3.9)<1e-5);
    CHECK(id!=other&&rejects([&]{a->body_state(other);}));
    CHECK(rejects([&]{b->remove(id);}));
    const auto actor=a->add_character({{2,1,0},up,{.3,1.8},.4});
    a->set_velocity(id,{1,0,0});
    a->set_velocity(actor,{0,-3,0});
    for(int i=0;i<5;++i)a->simulate(.02,2);
    auto before=a->body_state(id);
    auto saved=a->capture();
    const auto initial=a->support(actor);
    CHECK(initial);
    // 同一脚底间隙在缩短贴地距离后不再吸附，另一世界和已有快照不受影响。
    const CharacterMove walk{{-2,.15,0},up,{.3,1.8},{},.02,true};
    auto tuned=a->config();
    tuned.ground_snap_m=.04;
    CHECK(a->validate_config(tuned)&&a->move_character(walk).grounded);
    CHECK(a->apply_config(tuned)&&!a->move_character(walk).grounded);
    CHECK(b->move_character(walk).grounded);
    for(const auto invalid:{WorldConfig{64},WorldConfig{32,-1},WorldConfig{32,.22,NAN},
                           WorldConfig{32,.22,.25,INFINITY}}){
        CHECK(!a->validate_config(invalid)&&!a->apply_config(invalid));
        CHECK(a->config().body_capacity==32&&a->config().ground_snap_m==.04);
        CHECK(a->body_state(id).position.x==before.position.x&&a->support(actor));
    }
    CHECK(!b->restore(*saved)&&b->body_state(other).position.x==0);
    for(int i=0;i<10;++i)a->simulate(.02,2);
    auto after=a->body_state(id);
    CHECK(after.position.x>before.position.x);
    a->set_character_up(actor,{1,0,0});
    a->set_velocity(id,{5,1,0});
    CHECK(a->restore(*saved));
    CHECK(a->config().ground_snap_m==.04);
    const auto recovered=a->support(actor);
    CHECK(recovered&&recovered->body==initial->body);
    CHECK(a->body_state(id).position.x==before.position.x&&a->body_state(id).velocity.x==before.velocity.x);
    for(int i=0;i<10;++i)a->simulate(.02,2);
    CHECK(std::abs(a->body_state(id).position.x-after.position.x)<1e-6);
    CHECK(a->restore(*saved));
    CHECK(rejects([&]{a->simulate(0,1);}));
    CHECK(rejects([&]{a->simulate(.02,0);}));
    CHECK(rejects([&]{a->add_cylinder({{},{},1,1});}));
    CHECK(rejects([&]{a->set_velocity(id,{NAN,0,0});}));
    CHECK(rejects([&]{a->support(id);}));
    CHECK(rejects([&]{a->body_state({});}));
    CHECK(rejects([&]{a->set_character_up(id,up);}));
    CHECK(rejects([&]{a->move_kinematic(id,{{},up,forward},.02);}));
    a->remove(actor);
    CHECK(!a->restore(*saved)&&rejects([&]{a->remove(actor);}));
    const auto before_change=a->capture();
    a->remove(id);
    const auto replacement=a->add_box({{0,2,0},up,{.5,.5,.5}});
    CHECK(id!=replacement&&rejects([&]{a->body_state(id);}));
    CHECK(!a->restore(*before_change)&&a->body_state(replacement).position.y==2);
    const auto temporary=a->add_cylinder({{},up,.2,1});
    a->remove(temporary);
    CHECK(rejects([&]{a->remove(temporary);}));

    // 只做角色扫掠时也会反复增删临时体。复用槽位不能复活首个句柄或快照。
    auto isolated=make_world({16});
    const Cylinder obstacle{{},up,.4,1};
    const auto first=isolated->add_cylinder(obstacle);
    const auto start=isolated->capture();
    auto current=first;
    for(unsigned i=0;i<256;++i){
        isolated->remove(current);
        current=isolated->add_cylinder(obstacle);
    }
    CHECK(current!=first&&rejects([&]{isolated->remove(first);}));
    CHECK(!isolated->restore(*start));
    isolated->remove(current);
    const auto step=isolated->move_character({{},up,{.3,1.8},{1,0,0},.1,false});
    CHECK(std::abs(step.foot.x-.1)<1e-5&&!step.grounded&&!step.hit_ceiling);
}
