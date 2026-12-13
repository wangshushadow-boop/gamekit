#include "gamekit/simulation/executor.hpp"
#include <stdexcept>

namespace gamekit::simulation {
Executor::Executor(unsigned workers){
    if(!workers)throw std::invalid_argument("工作线程数必须为正");
    threads_.reserve(workers);
    try{
        for(unsigned i=0;i<workers;++i)threads_.emplace_back([this]{worker();});
    }catch(...){
        shutdown();
        throw;
    }
}

Executor::~Executor(){
    shutdown();
}

void Executor::shutdown() noexcept {
    {
        std::lock_guard lock(mutex_);
        stopping_=true;
    }
    ready_.notify_all();
    for(auto& thread:threads_)thread.join();
}

void Executor::enqueue(std::packaged_task<void()> job){
    {
        std::lock_guard lock(mutex_);
        if(stopping_)throw std::logic_error("执行器已关闭");
        queue_.push_back(std::move(job));
    }
    ready_.notify_one();
}

void Executor::worker(){
    for(;;){
        std::packaged_task<void()> job;
        {
            std::unique_lock lock(mutex_);
            ready_.wait(lock,[this]{return stopping_||!queue_.empty();});
            // 关闭时继续排空队列，已提交任务的结果由各自的 future 交给宿主。
            if(queue_.empty())return;
            job=std::move(queue_.front());
            queue_.pop_front();
        }
        job();
    }
}
}
