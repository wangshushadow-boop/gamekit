#include "gamekit/simulation/clock.hpp"
#include "gamekit/simulation/executor.hpp"
#include "gamekit/simulation/budget.hpp"
#include <atomic>
#include <limits>
using namespace gamekit::simulation;
int main(){
    BudgetManager budget;
    budget.begin(1,0);
    if(!budget.admit(false)||budget.admit(false)||!budget.admit(true))return 6;
    for(auto ms:{-1.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()}){
        try{budget.begin(8,ms);return 7;}catch(const std::invalid_argument&){}
        if(budget.admit(false))return 8;
    }
    Clock source(50,4),restored(50,4);
    source.accumulate(15);
    auto checkpoint=source.capture();
    if(!restored.restore(checkpoint)||restored.accumulate(5)!=1||source.backlog()!=15)return 9;
    if(restored.accumulate(110)!=4||restored.dropped()!=30)return 10;
    auto dropped=restored.capture();
    for(auto invalid:std::initializer_list<Clock::Snapshot>{{60,4,0,0},{50,3,0,0},{50,4,20,0},
        {50,4,-1,0},{50,4,NAN,0},{50,4,0,-1},{50,4,0,INFINITY},{50,4,1,1}})
        if(restored.restore(invalid)||restored.backlog()!=0||restored.dropped()!=30)return 11;
    if(!source.restore(dropped)||source.dropped()!=30||source.backlog()!=0)return 12;
    for(int i=0;i<10000;++i){
        const auto dt=(i%37)*1.25;
        if(!restored.restore(source.capture())||source.accumulate(dt)!=restored.accumulate(dt)||
           source.backlog()!=restored.backlog()||source.dropped()!=restored.dropped())return 13;
    }
    Clock a(60,4),b(25,2);
    if(a.accumulate(50)!=3||a.backlog()!=0||b.accumulate(100)!=2||b.dropped()!=20)return 1;
    if(b.accumulate(30)!=0||a.accumulate(10)!=0||b.accumulate(10)!=1)return 2;
    for(unsigned id=0;id<60;++id){
        int count=0;
        for(unsigned i=0;i<60;++i)count+=due(i,id,60,13);
        if(count!=13)return 3;
    }
    std::atomic_int done{};
    std::future<void> failed;
    {
        Executor pool(2);
        for(int i=0;i<30;++i)pool.submit(std::packaged_task<void()>([&]{++done;}));
        failed=pool.submit(std::packaged_task<void()>([]{throw std::logic_error("task");}));
    }
    if(done!=30)return 4;
    try{failed.get();return 5;}catch(const std::logic_error&){}
}
