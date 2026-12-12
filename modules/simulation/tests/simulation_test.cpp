#include "gamekit/simulation/clock.hpp"
#include "gamekit/simulation/executor.hpp"
#include "gamekit/simulation/budget.hpp"
#include <atomic>
using namespace gamekit::simulation;
int main(){
    BudgetManager budget;
    budget.begin(1,0);
    if(!budget.admit(false)||budget.admit(false)||!budget.admit(true))return 6;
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
