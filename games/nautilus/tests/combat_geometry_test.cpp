#include "nautilus/systems/combat_geometry.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const auto geometry=CombatGeometry::load(argv[1]);
    CHECK(geometry.blade("sword_blade")&&geometry.blade("axe_blade")&&geometry.shield("shield")&&geometry.shield("sword")&&geometry.projectile_origin("bow"));
    CHECK(!geometry.blade("missing"));
    const auto human=body_capsule({0,0,0},{0,1,0},0,geometry.body(NAUTILUS_PLAYER));
    const auto raised=body_capsule({0,0,0},{0,1,0},2,geometry.body(NAUTILUS_PLAYER));
    const Segment hit{{-2,.8,0},{2,.8,0}},miss{{-2,3,0},{2,3,0}};
    CHECK(segment_capsule(hit,human)&&!segment_capsule(miss,human));
    CHECK(!segment_capsule(hit,raised)&&segment_capsule(miss,raised));
    const auto ray=ray_capsule(hit,human);
    CHECK(ray&&std::abs(*ray-(2-.48)/4)<1e-8);
    CHECK(!ray_capsule({{-2,3,0},{2,3,0}},human));
    CHECK(ray_capsule({{0,.8,0},{0,.8,0}},human)==0.);
    CHECK(!ray_capsule({{2,.8,0},{2,.8,0}},human));
    CHECK(ray_capsule({{0,3,0},{0,0,0}},human));
    const SocketFrame f{{-1,.8,0},{0,0,1},{0,1,0},{1,0,0}};
    CHECK(valid_socket(f));
    const ShieldProfile shield{{0,0,0},{.3,.3,.075},.35};
    const auto block=segment_box(hit,f,shield);
    CHECK(block&&*block<*ray);
    CHECK(!segment_box({{-2,.8,1},{2,.8,1}},f,shield));
    auto invalid=f;invalid.x={0,0,0};CHECK(!valid_socket(invalid));
    CHECK(!segment_box(hit,invalid,shield));
    CHECK(geometry.phase("sword_regular_a",0,.2,.6)==0);
    CHECK(geometry.phase("sword_regular_a",.2,.2,.6)==.48);
    CHECK(geometry.phase("sword_regular_a",.6,.2,.6)==1);
    CHECK(geometry.phase("sword_regular_b",.2,.2,.6)==.46);
    return 0;
}
