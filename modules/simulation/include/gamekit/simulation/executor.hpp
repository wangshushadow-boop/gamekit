#pragma once
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <vector>

namespace gamekit::simulation {
// 每个任务拥有独立完成通知。宿主负责防止同一份可变数据被重复调度。
class Executor {
public:
    explicit Executor(unsigned workers);
    ~Executor();
    Executor(const Executor&)=delete;
    Executor& operator=(const Executor&)=delete;
    std::future<void> submit(std::packaged_task<void()> task);
private:
    void shutdown()noexcept;
    void worker();
    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::condition_variable ready_;
    bool stopping_=false;
    std::deque<std::packaged_task<void()>> queue_;
};
}
