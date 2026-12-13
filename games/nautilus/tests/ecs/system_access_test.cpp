#include "nautilus/ecs/systems/system_access.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

namespace {
struct System {int phase;SystemAccess access;};
constexpr System observe{0,{.reads=components<MotionState,BehaviorState>}};
constexpr System move{0,{.reads=components<ActorInputState>,.writes=components<MotionState>}};
constexpr System react{0,{.reads=components<BehaviorState>,.writes=components<ReactionState>}};
static_assert(valid_system_access(std::array{observe,react}));
static_assert(!valid_system_access(std::array{observe,react,move}));
static_assert(!valid_system_access(std::array{move,observe}));
static_assert(!valid_system_access(std::array{move,move}));
static_assert(valid_system_access(std::array{move,System{1,observe.access},System{2,move.access}}));

void rejected(auto attempt){
    try{attempt();CHECK(false);}
    catch(const std::logic_error&){}
}

void batch_motion(){
    ActorWorld actors;
    CHECK(actors.append(ActorRuntime(30)));
    CHECK(actors.append(ActorRuntime(10)));
    ActorStepExchange exchange;
    const auto step=exchange.begin(actors);
    rejected([&]{step.command(0,10,{});});
    rejected([&]{step.command(2,10,{});});
    rejected([&]{step.input(0,30);});
    // 采样顺序与运动顺序不同，交接仍按本步对应的角色取值。
    step.command(1,10,{3.,.5});
    step.command(0,30,{6.,1.});
    rejected([&]{step.command(0,30,{});});
    rejected([&]{step.input(0,10);});
    rejected([&]{step.motion(0,30,true);});
    CHECK(step.input(0,30).walk_speed==6.);
    rejected([&]{step.input(0,30);});
    rejected([&]{step.motion(0,10,false);});
    step.motion(0,30,true);
    rejected([&]{step.motion(0,30,false);});
    rejected([&]{step.approaching(0,30);});
    const auto input=step.input(1,10);
    CHECK(input.walk_speed==3.&&input.environment_scale==.5);
    step.motion(1,10,false);
    rejected([&]{step.approaching(1,30);});
    CHECK(!step.approaching(1,10)&&step.approaching(0,30));
}

void prediction_and_reuse(){
    ActorWorld actors;
    CHECK(actors.append(ActorRuntime(5)));
    CHECK(actors.append(ActorRuntime(7)));
    ActorStepExchange exchange;
    // 预测只推进第二行，不允许把第一行映射到同一个结果槽。
    const auto prediction=exchange.begin(actors,1);
    rejected([&]{prediction.command(0,5,{});});
    prediction.command(1,7,{});
    CHECK(prediction.input(1,7).environment_scale==1.);
    prediction.motion(1,7,true);
    CHECK(prediction.approaching(1,7));
    const auto next=exchange.begin(actors,1);
    rejected([&]{prediction.approaching(1,7);});
    rejected([&]{prediction.command(1,7,{});});
    rejected([&]{next.input(1,7);});
    rejected([&]{next.approaching(1,7);});
    next.command(1,7,{});
    // 控制权变化后，即使槽位和角色编号相同，旧命令也不能再生效。
    CHECK(actors.acquire(7,2,3));
    rejected([&]{next.input(1,7);});
    rejected([&]{exchange.begin(actors,2);});
}
}

int main(){
    batch_motion();
    prediction_and_reuse();
}
