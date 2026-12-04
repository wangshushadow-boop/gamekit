#pragma once
#include <chrono>
#include <cstdint>
namespace nautilus {
// 软预算仅限制远端闲置更新；到达最长延迟时强制执行，绝不丢弃必要事件。
class BudgetManager {
public:
    void begin(uint32_t count,double ms) noexcept{
        limit_=count;ms_=ms;used_=0;start_=ms>0?Clock::now():Clock::time_point{};
    }
    bool admit(bool overdue) noexcept{
        if(!overdue&&(used_>=limit_||(ms_>0&&std::chrono::duration<double,std::milli>(Clock::now()-start_).count()>=ms_)))return false;
        ++used_;return true;
    }
private:
    using Clock=std::chrono::steady_clock;
    Clock::time_point start_{};
    uint32_t limit_=0,used_=0;
    double ms_=0;
};
}
