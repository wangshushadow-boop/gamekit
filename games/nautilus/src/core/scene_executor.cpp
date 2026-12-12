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
void SceneExecutor::run(std::size_t count,const std::function<void(std::size_t)>& step){
    if(!count)return;
    std::unique_lock lock(mutex_);
    if(step_)throw std::logic_error("场景批次不能重入");
    next_=0;remaining_=count_=count;step_=&step;failure_=nullptr;
    ready_.notify_all();
    finished_.wait(lock,[this]{return !remaining_;});
    step_=nullptr;
    // 必须等待其他场景退出后再传播异常，防止工作线程引用已经销毁的批次。
    if(failure_)std::rethrow_exception(failure_);
}
void SceneExecutor::worker(){
    std::unique_lock lock(mutex_);
    for(;;){
        ready_.wait(lock,[this]{return stopping_||next_<count_;});
        if(stopping_)return;
        const auto index=next_++;
        const auto* step=step_;
        lock.unlock();
        std::exception_ptr error;
        try{(*step)(index);}catch(...){error=std::current_exception();}
        lock.lock();
        if(error&&!failure_)failure_=error;
        if(!--remaining_)finished_.notify_one();
    }
}
}
