#include "gamekit/simulation/executor.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <future>
#include <stdexcept>
#include <vector>

using gamekit::simulation::Executor;
int main(){
    try{Executor invalid(0);return 1;}catch(const std::invalid_argument&){}

    std::array<std::atomic<unsigned>,19> calls{};
    std::atomic_int done{};
    std::future<void> failed;
    {
        Executor pool(3);
        for(unsigned round=1;round<=100;++round){
            std::vector<std::future<void>> tasks;
            for(std::size_t i=0;i<calls.size();++i){
                tasks.push_back(pool.submit([&,i,round]{
                    ++calls[i];
                    if(round==51&&i==3)throw std::runtime_error("测试任务异常");
                }));
            }
            unsigned errors=0;
            for(auto& task:tasks){
                try{task.get();}catch(const std::runtime_error&){++errors;}
            }
            if(errors!=(round==51?1u:0u))return 2;
            for(const auto& count:calls)if(count!=round)return 3;
        }
        // 不等待完成通知，验证析构排空和异常传递。
        for(int i=0;i<30;++i)pool.submit([&]{++done;});
        failed=pool.submit([]{throw std::logic_error("task");});
    }
    if(done!=30)return 4;
    try{failed.get();return 5;}catch(const std::logic_error&){}
}
