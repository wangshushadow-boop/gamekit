#pragma once
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace gamekit::simulation {
// 宿主保证任务之间的数据隔离，并在所有提交结束后销毁执行器。
class Executor {
public:
    explicit Executor(unsigned workers);
    ~Executor();
    Executor(const Executor&)=delete;
    Executor& operator=(const Executor&)=delete;

    template<class Task>
    std::future<void> submit(Task&& task){
        std::packaged_task<void()> job(std::forward<Task>(task));
        auto done=job.get_future();
        enqueue(std::move(job));
        return done;
    }

private:
    void enqueue(std::packaged_task<void()> job);
    void shutdown() noexcept;
    void worker();

    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<std::packaged_task<void()>> queue_;
    bool stopping_=false;
};
}
