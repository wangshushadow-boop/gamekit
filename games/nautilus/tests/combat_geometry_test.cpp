#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "nautilus/ecs/world/world_query.hpp"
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
    const auto human=body_capsule({0,0,0},{0,1,0},0,geometry.body(NAUTILUS_APPEARANCE_HUMAN));
    const auto raised=body_capsule({0,0,0},{0,1,0},2,geometry.body(NAUTILUS_APPEARANCE_HUMAN));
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
    // 权威和预测都用同一个最近接触累加器，枚举顺序不改变同距目标。
    WorldRayTrace first(hit.a,{1,0,0},4.),second(hit.a,{1,0,0},4.);
    first.actor(8,human);first.actor(3,human);
    second.actor(3,human);second.actor(8,human);
    CHECK(first.contact().actor==3&&second.contact().actor==3);
    CHECK(std::abs(first.contact().distance-second.contact().distance)<1e-9);
    WorldRayTrace guarded(hit.a,{1,0,0},4.);
    guarded.actor(3,human,std::pair{f,shield});
    CHECK(guarded.contact().shield&&guarded.contact().distance<first.contact().distance);
    guarded.obstacle({0,0,0},{0,1,0},.1,1.8);
    CHECK(guarded.contact().shield); // 更远的障碍不能覆盖最近盾面
    WorldRayTrace obstacle({-2,.8,0},{1,0,0},4.);
    obstacle.actor(3,human);
    obstacle.obstacle({0,0,0},{0,1,0},1.,1.8);
    CHECK(obstacle.contact().hit&&!obstacle.contact().actor&&std::abs(obstacle.contact().distance-1.)<1e-9);
    CHECK(geometry.phase("sword_regular_a",0,.2,.6)==0);
    CHECK(geometry.phase("sword_regular_a",.2,.2,.6)==.48);
    CHECK(geometry.phase("sword_regular_a",.6,.2,.6)==1);
    CHECK(geometry.phase("sword_regular_b",.2,.2,.6)==.46);
    return 0;
}
