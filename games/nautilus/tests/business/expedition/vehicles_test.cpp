#include "nautilus/business/expedition/vehicles.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::expedition::vehicles;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char**){
    CHECK(argc==2);
    const InstanceAddress dock{1,10},orbit{1,20};
    const Eligibility pilot{dock,true,true,2,2},passenger{dock,true,false};
    Service fleet;
    CHECK(!fleet.create(1,dock,0)&&!fleet.create(1,{},2));
    CHECK(!fleet.create(1,dock,2,{0})&&!fleet.create(1,dock,2,{42,42}));
    CHECK(fleet.create(1,dock,3,{41,42})&&fleet.at(dock));
    CHECK(!fleet.create(2,dock,2,{42})&&fleet.create(2,dock,2,{43}));
    CHECK(!fleet.plan_board(1,0,7,passenger)&&!fleet.plan_board(1,3,7,pilot));
    CHECK(!fleet.plan_board(1,0,7,{orbit,true,true}));
    CHECK(!fleet.plan_board(1,0,7,{dock,true,true,3,2}));

    const auto first=fleet.plan_board(1,0,7,pilot);
    const auto rival=fleet.plan_board(1,0,8,pilot);
    const auto other=fleet.plan_board(2,0,7,pilot);
    CHECK(first&&rival&&other&&!fleet.aboard(7));
    CHECK(!fleet.commit(*first,passenger)&&fleet.commit(*first,pilot));
    CHECK(!fleet.commit(*first,pilot)&&!fleet.commit(*rival,pilot)&&!fleet.commit(*other,pilot));
    CHECK(fleet.aboard(7)==1&&!fleet.aboard(8));
    const auto second=fleet.plan_board(1,2,8,passenger);
    CHECK(second&&fleet.commit(*second,passenger));
    const auto original=*fleet.view(1);
    CHECK(!fleet.plan_board(1,0,8,pilot)&&!fleet.refit(1,2));
    CHECK(!fleet.handover(1,7,8,passenger)&&fleet.view(1)==original);
    CHECK(fleet.handover(1,7,8,pilot)&&fleet.view(1)->driver()==8);
    CHECK(!fleet.drive(1,7,pilot,{0,0,1},5,1));
    CHECK(!fleet.drive(1,8,passenger,{0,0,1},5,1));
    CHECK(!fleet.drive(1,8,pilot,{0,0,2},5,1));
    const auto step=fleet.drive(1,8,pilot,{0,0,1},5,.5);
    CHECK(step&&step->delta.z==2.5);
    const auto change=fleet.plan_board(1,1,7,passenger);
    CHECK(change&&fleet.commit(*change,passenger)&&fleet.refit(1,2));

    const auto manifest=*fleet.view(1);
    CHECK(!fleet.transfer(original,orbit)&&!fleet.transfer(manifest,{}));
    CHECK(fleet.view(1)==manifest&&fleet.transfer(manifest,orbit));
    const auto arrived=*fleet.view(1);
    CHECK(arrived.address==orbit&&arrived.crew()==std::vector<uint64_t>({8,7}));
    CHECK(arrived.cargo==std::vector<uint64_t>({41,42})&&!fleet.drive(1,8,pilot,{0,0,1},1,1));
    CHECK(fleet.valid_for([&](auto a){return a==dock||a==orbit;},
        [&](auto c,auto a){return a==orbit&&(c==7||c==8);}));
    CHECK(!fleet.valid_for([](auto){return true;},[](auto c,auto){return c!=7;}));

    const auto saved=YAML::Dump(fleet.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.view(1)==arrived&&restored.aboard(7)==1);
    auto damaged=YAML::Load(saved);
    damaged[1]["seats"][0]=7;
    CHECK(!restored.restore(damaged));
    damaged=YAML::Load(saved);
    damaged[1]["cargo"][0]=42;
    CHECK(!restored.restore(damaged)&&YAML::Dump(restored.save())==saved);
    CHECK(restored.leave(1,8)&&!restored.aboard(8)&&!restored.view(1)->driver());
}
