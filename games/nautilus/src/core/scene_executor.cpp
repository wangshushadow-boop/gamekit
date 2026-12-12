#include "nautilus/core/scene_executor.hpp"
#include <stdexcept>

namespace nautilus {
SceneExecutor::SceneExecutor(unsigned workers){
    if(!workers)throw std::invalid_argument("场景线程数不能为零");
    threads_.reserve(workers);
    try{
        for(unsigned i=0;i<workers;++i)threads_.emplace_back([this]{worker();});
    }catch(...){shutdown();throw;}
}
SceneExecutor::~SceneExecutor(){shutdown();}
void SceneExecutor::shutdown()noexcept{
    {
        std::lock_guard lock(mutex_);
        stopping_=true;
    }
    ready_.notify_all();
    for(auto& thread:threads_)thread.join();
}
std::future<void> SceneExecutor::submit(std::packaged_task<void()> task){
    auto done=task.get_future();
    {
        std::lock_guard lock(mutex_);
        if(stopping_)throw std::logic_error("场景线程池已关闭");
        queue_.push_back(std::move(task));
    }
    ready_.notify_one();
    return done;
}
void SceneExecutor::worker(){
    for(;;){
        std::packaged_task<void()> task;
        {
            std::unique_lock lock(mutex_);
            ready_.wait(lock,[this]{return stopping_||!queue_.empty();});
            if(queue_.empty())return;
            task=std::move(queue_.front());
            queue_.pop_front();
        }
        // 异常由对应 future 转交宿主。关闭时继续排空已接受的任务。
        task();
    }
}
}
