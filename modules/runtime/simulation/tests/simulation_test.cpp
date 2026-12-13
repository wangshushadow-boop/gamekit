#include "gamekit/simulation/budget.hpp"
#include "gamekit/simulation/clock.hpp"
#include "gamekit/simulation/scheduler.hpp"
#include <initializer_list>
#include <iostream>
#include <limits>

using namespace gamekit::simulation;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<" "<<#x<<'\n';return 1;}}while(false)

int main(){
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    constexpr double inf=std::numeric_limits<double>::infinity();

    Budget count(1,0);
    CHECK(count.admit(10,false)&&!count.admit(10,false)&&count.admit(10,true));
    Budget timed(2,5);
    CHECK(timed.admit(4,false)&&!timed.admit(5,false)&&timed.admit(6,true));
    Budget empty(0,0);
    CHECK(!empty.admit(0,false)&&empty.admit(0,true));
    Budget valid(1,1);
    for(double ms:{-1.0,nan,inf}){
        try{Budget invalid(8,ms);return 1;}catch(const std::invalid_argument&){}
        CHECK(!valid.admit(ms,false));
    }
    CHECK(valid.admit(0,false));

    for(auto hz:{0u,50u}){
        try{Clock invalid(hz,hz?0:4);return 1;}catch(const std::invalid_argument&){}
    }
    Clock tuned(25,4);
    CHECK(tuned.advance(20).backlog_ms==20);
    const auto original=tuned.config();
    for(auto invalid:std::initializer_list<ClockConfig>{{0,1},{40,0},{50,1},{100,2}}){
        CHECK(!tuned.validate_config(invalid)&&!tuned.apply_config(invalid));
        CHECK(tuned.config()==original&&tuned.capture().backlog_ms==20);
    }
    const ClockConfig faster{40,2};
    CHECK(tuned.validate_config(faster)&&tuned.config()==original);
    CHECK(tuned.apply_config(faster)&&tuned.config()==faster);
    Clock resumed(40,2);
    CHECK(resumed.restore(tuned.capture())&&resumed.advance(5).steps==1);
    const auto catch_up=tuned.advance(35);
    CHECK(catch_up.steps==2&&catch_up.dropped_ms==5);
    CHECK(tuned.apply_config(original)&&tuned.capture().dropped_ms==5);
    CHECK(tuned.advance(120).steps==3);

    Clock source(50,4),restored(50,4);
    CHECK(source.advance(15).steps==0);
    CHECK(restored.restore(source.capture()));
    CHECK(restored.advance(5).steps==1&&source.capture().backlog_ms==15);
    const auto frame=restored.advance(110);
    CHECK(frame.input_ms==110&&frame.steps==4&&frame.backlog_ms==0&&frame.dropped_ms==30);
    const auto dropped=restored.capture();
    for(auto invalid:std::initializer_list<Clock::Snapshot>{{60,4,0,0},{50,3,0,0},{50,4,20,0},
        {50,4,-1,0},{50,4,nan,0},{50,4,0,-1},{50,4,0,inf},{50,4,1,1}}){
        CHECK(!restored.restore(invalid));
        CHECK(restored.capture().backlog_ms==0&&restored.capture().dropped_ms==30);
    }
    CHECK(source.restore(dropped)&&source.capture().dropped_ms==30);
    for(int i=0;i<10000;++i){
        const auto dt=(i%37)*1.25;
        CHECK(restored.restore(source.capture()));
        const auto a=source.advance(dt),b=restored.advance(dt);
        CHECK(a.steps==b.steps&&a.backlog_ms==b.backlog_ms&&a.dropped_ms==b.dropped_ms);
    }

    Clock a(60,4),b(25,2);
    CHECK(a.advance(50).steps==3&&a.capture().backlog_ms==0);
    CHECK(b.advance(100).steps==2&&b.capture().dropped_ms==20);
    CHECK(b.advance(30).steps==0&&a.advance(10).steps==0&&b.advance(10).steps==1);
    Clock capped(50,10);
    CHECK(capped.advance(7).backlog_ms==7);
    for(double ms:{-1.0,nan,inf})CHECK(capped.advance(ms).steps==0);
    const auto stalled=capped.advance(1000);
    CHECK(stalled.steps==10&&stalled.dropped_ms==807&&stalled.backlog_ms==0);

    CHECK(due(1,2,60,0)&&due(1,2,60,60)&&due(1,2,60,90));
    for(unsigned id=0;id<60;++id){
        unsigned updates=0;
        for(unsigned tick=0;tick<60;++tick)updates+=due(tick,id,60,13);
        CHECK(updates==13);
    }
}
