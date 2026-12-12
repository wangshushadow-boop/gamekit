#pragma once
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace nautilus {
// 只有宿主线程能发起批次。任务按索引领取，每个索引独占一个场景和结果槽。
// 不跨帧排队；run 返回（包括异常）后调用方才能再次改动场景集合。
class SceneExecutor {
public:
    explicit SceneExecutor(unsigned workers);
    ~SceneExecutor();
    SceneExecutor(const SceneExecutor&)=delete;
    SceneExecutor& operator=(const SceneExecutor&)=delete;
    void run(std::size_t count,const std::function<void(std::size_t)>& step);
private:
    void shutdown()noexcept;
    void worker();
    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::condition_variable ready_,finished_;
    bool stopping_=false;
    std::size_t next_=0,count_=0,remaining_=0;
    const std::function<void(std::size_t)>* step_=nullptr;
    std::exception_ptr failure_;
};
}
