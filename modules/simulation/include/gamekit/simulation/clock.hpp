#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace gamekit::simulation {
struct Frame {double input_ms;uint32_t steps;double backlog_ms,dropped_ms;};

// 每个独立时间域持有一个累积器。最大追帧数限制单次工作量，超额时间单独报告。
class Clock {
public:
    Clock(uint32_t hz,uint32_t max_steps):step_ms_(1000./(hz?hz:1)),max_steps_(max_steps){
        if(!hz||!max_steps)throw std::invalid_argument("模拟频率和追帧数必须为正");
    }
    uint32_t accumulate(double elapsed_ms) noexcept {
        dropped_=0;
        if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return 0;
        const double total=accumulator_+elapsed_ms,cap=step_ms_*max_steps_;
        dropped_=std::max(0.,total-cap);
        if(total>=cap){accumulator_=0;return max_steps_;}
        const auto steps=static_cast<uint32_t>(std::min<double>(max_steps_,std::floor(total/step_ms_+1e-10)));
        accumulator_=std::max(0.,total-steps*step_ms_);
        return steps;
    }
    void reset() noexcept {accumulator_=dropped_=0;}
    double backlog()const noexcept{return accumulator_;}
    double dropped()const noexcept{return dropped_;}
private:
    double step_ms_;
    uint32_t max_steps_;
    double accumulator_=0,dropped_=0;
};

// 按实体编号错峰。余数累积保证非整除频率在每秒内也执行恰好 hz 次。
constexpr bool due(uint64_t tick,uint64_t id,uint32_t base_hz,uint32_t hz) noexcept {
    if(!hz||hz>=base_hz)return true;
    const auto phase=(tick%base_hz+id%base_hz)%base_hz;
    return phase*hz%base_hz<hz;
}
}
