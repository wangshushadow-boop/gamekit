#include "gamekit/ai/ai_calculator.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace gamekit::ai;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(){
    Rule r{10,90,1,0,0,AI_VISIBLE|AI_ALIVE|AI_HOSTILE,0,AI_WEIGHTED,0,1,2,3};
    std::array<Candidate,5> c{{{9,2,0,0,0,15,0},{2,2,0,0,0,15,0},{3,1,100,0,0,15,0},{4,11,0,0,0,15,0},{5,1,0,0,0,7,0}}};
    std::array<uint32_t,5> mask{};
    CHECK(calculate_perception(r,c,mask)==0);
    CHECK((mask==std::array<uint32_t,5>{1,1,0,0,0}));
    TargetResult target{};CHECK(select_target(r,c,target)==0&&target.id==2&&target.index==1);
    r.threat_weight=10;c[0].threat=1;
    CHECK(select_target(r,c,target)==0&&target.id==9);
    r.threat_weight=0;r.priority_weight=10;c[1].priority=1;
    CHECK(select_target(r,c,target)==0&&target.id==2);
    CHECK(select_target(r,{},target)==0&&target.id==0&&target.index==UINT32_MAX);
    auto invalid=c;invalid[4].distance_m=-1;
    CHECK(calculate_perception(r,invalid,mask)==AI_INVALID_ARGUMENT&&mask[0]==1);
    CHECK(select_target(r,invalid,target)==AI_INVALID_ARGUMENT&&target.id==0);
    std::array<ActionOption,3> options{{{7,1,-2,0},{4,1,-2,0},{8,0,100,0}}};
    uint32_t action=99;CHECK(choose_action(options,action)==0&&action==4);
    CHECK(choose_action({},action)==0&&action==AI_IDLE);
    options[0].score=std::numeric_limits<float>::quiet_NaN();
    CHECK(choose_action(options,action)==AI_INVALID_ARGUMENT&&action==AI_IDLE);
    Vec3 v{};CHECK(calculate_steering({{3,0,4},10,1},v)==0&&v.x==-6&&v.z==-8);
    CHECK(calculate_steering({{0,0,0},2,0},v)==0&&v.x==0&&v.z==0);
    std::array<Vec3,5> formation{};
    CHECK(calculate_formation({5,3,2},formation)==0&&formation[0].x==-2&&formation[2].x==2&&formation[3].x==-1&&formation[4].z==-2);
    CHECK(calculate_formation({6,3,2},formation)==AI_INVALID_ARGUMENT);
    DecisionInput i{0,5,1,.2f,3,1};Intent out{};
    CHECK(decide(r,i,c,out)==0&&out.action==AI_ATTACK&&out.target_id==2);
    i.can_attack=0;CHECK(decide(r,i,c,out)==0&&out.action==AI_IDLE&&out.target_id==2);
    i.attack_range_m=1;CHECK(decide(r,i,c,out)==0&&out.action==AI_MOVE);
    i.health_ratio=.1f;CHECK(decide(r,i,c,out)==0&&out.action==AI_RETREAT);
    auto policy=r;policy.targeting=AI_HIGHEST_THREAT;
    policy.retreat_score=-1;
    CHECK(!decide(policy,i,c,out)&&out.target_id==9&&out.action==AI_MOVE);
    policy.targeting=AI_NEAREST;
    CHECK(!decide(policy,i,c,out)&&out.target_id==2);
    policy.idle_score=5;
    CHECK(!decide(policy,i,c,out)&&out.action==AI_IDLE);
    policy.targeting=99;
    CHECK(!valid_rule(policy));
    std::array<UtilityTerm,2> terms{{{4,2},{3,-1}}};double utility=0.;
    CHECK(!score_behavior(terms,utility)&&utility==5.);
    terms[0].weight=std::numeric_limits<double>::infinity();
    CHECK(score_behavior(terms,utility)==AI_INVALID_ARGUMENT&&utility==5.);
    i.health_ratio=0;CHECK(decide(r,i,c,out)==0&&out.target_id==0&&out.action==AI_IDLE);
    std::array<DecisionInput,3> inputs{{{0,5,1,.2f,3,1},{5,1,1,.2f,3,1},{2,3,1,.2f,3,1}}};
    std::array<Intent,3> results{};
    CHECK(decide_batch(r,inputs,c,results)==0&&results[0].action==AI_ATTACK&&results[1].error==AI_INVALID_ARGUMENT&&results[2].action==AI_IDLE);
    CHECK(decide_batch(r,{},{},{})==0);
    std::cout<<"AI algorithms passed\n";
}
