#pragma once
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <vector>

namespace nautilus {
// 每个任务拥有独立完成通知。SceneManager 保证同一场景最多有一个排队或运行中的任务。
class SceneExecutor {
public:
    explicit SceneExecutor(unsigned workers);
    ~SceneExecutor();
    SceneExecutor(const SceneExecutor&)=delete;
    SceneExecutor& operator=(const SceneExecutor&)=delete;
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
