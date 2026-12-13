#include "nautilus/business/civilization/offline.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus::business::civilization::offline;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char**){
    CHECK(argc==2);
    Service service;
    CHECK(!service.plan_catch_up(11,0)&&!service.report(11,1,0));
    CHECK(!service.disconnect(0,0)&&service.disconnect(11,0));
    CHECK(!service.disconnect(11,100)&&!service.plan_catch_up(12,100));
    const auto plan=service.plan_catch_up(11,100);
    CHECK(plan&&plan->begin_ms==0&&plan->end_ms==100);
    CHECK(!service.handoff(*plan,{3,3})&&!service.handoff(*plan,{0}));
    CHECK(!service.handoff({11,1,100,plan->generation}));
    // 丢弃未提交的副本，原检查点和重启后的补算区间一致。
    auto candidate=service;
    const Shift shift{12,1,2,80,{{3,{"seed",1},{"fruit",2}}}};
    CHECK(candidate.record(*plan,shift)&&!candidate.record(*plan,shift));
    CHECK(!candidate.handoff(*plan,{4})&&candidate.handoff(*plan,{3,4}));
    CHECK(service.plan_catch_up(11,100)==plan&&!service.report(11,1,100));
    Service loaded;
    CHECK(service.record(*plan,shift)&&!service.plan_catch_up(11,99));
    CHECK(loaded.restore(YAML::Load(YAML::Dump(service.save()))));
    CHECK(!loaded.record(*plan,shift));
    CHECK(!loaded.record(*plan,{13,1,2,10,shift.completed}));
    CHECK(loaded.plan_catch_up(11,100)==plan&&loaded.handoff(*plan,{3,4}));
    CHECK(!loaded.handoff(*plan)&&!loaded.plan_catch_up(11,101));
    const OfflineReport expected{*plan,{3,4},80,1,1,{},{shift}};
    CHECK(loaded.report(11,1,100)==expected);
    auto damaged=loaded.save();
    damaged["checkpoints"][0]["shifts"][0]["completed"][0]["output_count"]=0;
    CHECK(!loaded.restore(damaged)&&loaded.report(11,1,100)==expected);
    CHECK(service.restore(loaded.save())&&service.report(11,1,100)==expected);
    CHECK(!service.disconnect(11,99)&&service.disconnect(11,100));
    CHECK(!service.plan_catch_up(11,99));
    const auto zero=service.plan_catch_up(11,100);
    CHECK(zero&&zero->begin_ms==zero->end_ms&&service.handoff(*zero));
    CHECK(service.disconnect(11,100)&&!service.handoff(*zero));
    const auto again=service.plan_catch_up(11,100);
    CHECK(again&&again->generation!=zero->generation&&service.handoff(*again));

    constexpr auto production=Action::production;
    CHECK(!service.delegate(1,10,1,production,100,200));
    CHECK(!service.delegate(1,10,2,production,100,100));
    CHECK(service.delegate(1,10,2,production,100,200));
    CHECK(service.delegate(1,10,2,Action::repair,100,250));
    CHECK(!service.allows(1,10,2,production,99,true,true));
    CHECK(!service.allows(1,10,2,production,100,true,false));
    CHECK(!service.allows(1,10,2,production,100,false,true));
    CHECK(!service.allows(1,10,2,Action::disposal,100,true,true));
    CHECK(!service.allows(1,11,2,production,100,true,true));
    CHECK(!service.allows(1,10,3,production,100,true,true));
    const auto snapshot=YAML::Dump(service.save());
    CHECK(loaded.restore(YAML::Load(snapshot)));
    CHECK(loaded.report(11,1,199)->delegations.size()==2);
    CHECK(loaded.report(11,3,199)->delegations.empty());
    const std::vector<Delegation> active{{10,2,Action::repair,250}};
    CHECK(loaded.report(11,1,200)->delegations==active);
    CHECK(loaded.allows(1,10,2,production,199,true,true));
    CHECK(!loaded.allows(1,10,2,production,200,true,true));
    CHECK(loaded.delegate(1,10,2,Action::repair,200,0));
    CHECK(loaded.report(11,1,200)->delegations.empty());
    CHECK(!loaded.allows(1,10,2,Action::repair,200,true,true));
    const auto valid=[](uint64_t){return true;};
    const auto missing=[](uint64_t){return false;};
    CHECK(service.valid_for(100,valid,valid,valid)&&!service.valid_for(99,valid,valid,valid));
    CHECK(!service.valid_for(100,missing,valid,valid)&&!service.valid_for(100,valid,missing,valid));
    CHECK(!service.valid_for(100,valid,valid,missing));
    auto bad=YAML::Load(snapshot);
    bad["checkpoints"][0]["generation"]=0;
    CHECK(!service.restore(bad)&&YAML::Dump(service.save())==snapshot);
    bad=YAML::Load(snapshot);
    bad["delegations"][0]["action"]=99;
    CHECK(!service.restore(bad)&&YAML::Dump(service.save())==snapshot);
    service.forget_planet(10);
    CHECK(!service.allows(1,10,2,production,100,true,true));
    loaded.forget_player(2);
    loaded.forget_character(11);
    CHECK(loaded.valid_for(100,missing,missing,missing));
}
