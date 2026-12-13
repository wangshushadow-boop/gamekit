#include "gamekit/ai/ai.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace gamekit::ai;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
static void test_schedule() {
    Schedule schedule;
    std::uint32_t action = 99;
    CHECK(schedule.match(0, nullptr, action) == AI_OK && action == 0);
    ScheduleConfig config{24, {{22, 6, 205, 1}, {6, 12, 101, 1}, {18, 24, 310, 0}}};
    CHECK(schedule.validate_config(config) && schedule.apply_config(config));
    CHECK(schedule.match(0, nullptr, action) == AI_OK && action == 205);
    CHECK(schedule.match(5, nullptr, action) == AI_OK && action == 205);
    CHECK(schedule.match(6, nullptr, action) == AI_OK && action == 101);
    CHECK(schedule.match(12, nullptr, action) == AI_OK && action == 0);
    CHECK(schedule.match(18, nullptr, action) == AI_OK && action == 310);
    CHECK(schedule.match(22, nullptr, action) == AI_OK && action == 205);
    CHECK(schedule.match(24, nullptr, action) == AI_OK && action == 205);

    // 覆盖跨过时段边界，到期按当前时刻选择，不恢复旧行为，也不按日重复。
    const ActionOverride order{28, 31, 42};
    CHECK(schedule.match(27, &order, action) == AI_OK && action == 205);
    CHECK(schedule.match(28, &order, action) == AI_OK && action == 42);
    CHECK(schedule.match(30, &order, action) == AI_OK && action == 42);
    CHECK(schedule.match(31, &order, action) == AI_OK && action == 101);
    CHECK(schedule.match(52, &order, action) == AI_OK && action == 205);
    CHECK(schedule.match(28, nullptr, action) == AI_OK && action == 205);
    for (const ActionOverride invalid : {ActionOverride{5, 4, 1}, {5, 5, 1}, {1, 4, 0}})
        CHECK(schedule.match(2, &invalid, action) == AI_INVALID_ARGUMENT && action == 205);

    // 配置副本独立，非法变更不能替换已生效的时段。
    auto edited = schedule.config();
    edited.period_ticks = 0;
    CHECK(!schedule.validate_config(edited) && !schedule.apply_config(edited));
    for (const ScheduleWindow invalid : {ScheduleWindow{24, 1, 1, 1}, {1, 25, 1, 1},
                                         {4, 4, 1, 1}, {1, 2, 0, 1},
                                         {1, 2, 1, std::numeric_limits<float>::infinity()}}) {
        CHECK(!schedule.apply_config({24, {config.windows.front(), invalid}}));
        CHECK(schedule.match(24, nullptr, action) == AI_OK && action == 205);
    }
    CHECK(schedule.apply_config({7, {{0, 7, 2, -1}, {0, 1, 1, -1}}}));
    CHECK(schedule.match(7, nullptr, action) == AI_OK && action == 1);
    CHECK(schedule.match(UINT64_MAX, nullptr, action) == AI_OK && action == 2);
    CHECK(schedule.apply_config({1, {}}));
    CHECK(schedule.match(28, &order, action) == AI_OK && action == 42);
}

int main(){
    test_schedule();
    Rule r{10,90,1,0,0,AI_VISIBLE|AI_ALIVE|AI_HOSTILE,0,AI_WEIGHTED};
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
    options[2].enabled = 1;
    CHECK(choose_action(options, action) == AI_OK && action == 8);
    options[2].action = 0;
    CHECK(choose_action(options, action) == AI_INVALID_ARGUMENT && action == 8);
    options[2].action = 8;
    CHECK(choose_action({},action)==0&&action==0);
    options[0].score=std::numeric_limits<float>::quiet_NaN();
    CHECK(choose_action(options,action)==AI_INVALID_ARGUMENT&&action==0);
    const UtilityTerm terms[] = {{3, 2}, {4, -.5}};
    double score = 0;
    CHECK(score_behavior(terms, score) == AI_OK && score == 4);
    const UtilityTerm overflow[] = {{std::numeric_limits<double>::max(), 2}};
    CHECK(score_behavior(overflow, score) == AI_INVALID_ARGUMENT && score == 4);
    Vec3 v{};CHECK(calculate_steering({{3,0,4},10,1},v)==0&&v.x==-6&&v.z==-8);
    CHECK(calculate_steering({{0,0,0},2,0},v)==0&&v.x==0&&v.z==0);
    std::array<Vec3,5> formation{};
    CHECK(calculate_formation({5,3,2},formation)==0&&formation[0].x==-2&&formation[2].x==2&&formation[3].x==-1&&formation[4].z==-2);
    CHECK(calculate_formation({6,3,2},formation)==AI_INVALID_ARGUMENT);
    DecisionInput i{0,5,1,3};Intent out{};
    // 超过四项，任意行为 ID、任意标记。无目标时也能独立决策。
    std::array<Behavior,6> rules{{
        {900,0,0,AI_TARGET_PRESENT,-1},{42,1,2,AI_TARGET_NEAR,5},
        {17,0,0,AI_TARGET_FAR,1},{103,2,0,AI_TARGET_ANY,8},
        {76,0,0,AI_TARGET_NONE,2},{77,1,0,AI_TARGET_NEAR,5}
    }};
    CHECK(!decide(r,i,c,rules,out)&&out.action==42&&out.target_id==2);
    std::swap(rules[1],rules[5]);
    CHECK(!decide(r,i,c,rules,out)&&out.action==42);
    i.flags=0;CHECK(!decide(r,i,c,rules,out)&&out.action==900);
    i.near_range_m=1;CHECK(!decide(r,i,c,rules,out)&&out.action==17);
    i.flags=3;CHECK(!decide(r,i,c,rules,out)&&out.action==103);
    auto policy=r;policy.targeting=AI_HIGHEST_THREAT;
    CHECK(!decide(policy,i,c,rules,out)&&out.target_id==9);
    policy.targeting=AI_NEAREST;
    CHECK(!decide(policy,i,c,{},out)&&out.target_id==2&&out.action==0);
    // 两个距离经大半径归一化后同分，最近优先仍须比较原始距离。
    auto large=policy;
    large.radius_m=1.e9f;
    std::array<Candidate,2> close{{{1,2,0,0,0,15,0},{9,1,0,0,0,15,0}}};
    CHECK(select_target(large,close,target)==AI_OK&&target.id==9&&target.index==1);
    std::swap(close[0],close[1]);
    CHECK(select_target(large,close,target)==AI_OK&&target.id==9&&target.index==0);
    policy.targeting=99;CHECK(!valid_rule(policy));
    std::array<DecisionInput,3> inputs{{{0,5,1,3},{5,1,1,3},{2,3,1,3}}};
    std::array<Intent,3> results{};
    CHECK(!decide_batch(r,inputs,c,rules,results)&&results[0].action==42&&
          results[1].error==AI_INVALID_ARGUMENT&&results[2].action==76);
    for (std::size_t row = 0; row < inputs.size(); ++row) {
        Intent single{};
        CHECK(decide(r, inputs[row], c, rules, single) == results[row].error);
        CHECK(single.action == results[row].action && single.target_id == results[row].target_id &&
              single.score == results[row].score);
    }
    CHECK(!decide_batch(r,{},{},{},{}));
    // 只调整共享感知半径，非法规则不得覆盖上一批结果。
    auto tuned = r;
    tuned.radius_m = 1;
    CHECK(decide_batch(tuned, inputs, c, rules, results) == AI_OK);
    CHECK(results[0].target_id == 0 && results[0].action == 76);
    tuned.radius_m = 0;
    CHECK(decide_batch(tuned, inputs, c, rules, results) == AI_INVALID_ARGUMENT);
    CHECK(results[0].action == 76 && results[1].error == AI_INVALID_ARGUMENT && results[2].action == 76);
    CHECK(decide_batch(r, inputs, c, rules, results) == AI_OK && results[0].target_id == 2);
    rules[1].score=std::numeric_limits<float>::infinity();
    CHECK(decide_batch(r,inputs,c,rules,results)==AI_INVALID_ARGUMENT&&results[0].action==42);
    CHECK(!valid_behavior({1,1,1,AI_TARGET_ANY,0})&&!valid_behavior({0,0,0,AI_TARGET_ANY,1}));
    CHECK(!valid_behavior({1,0,0,999,2}));
    std::cout<<"AI algorithms passed\n";
}
