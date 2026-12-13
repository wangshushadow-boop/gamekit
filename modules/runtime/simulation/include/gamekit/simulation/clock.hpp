#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace gamekit::simulation {
struct Frame {
    double input_ms;
    uint32_t steps;
    double backlog_ms,dropped_ms;
};

struct ClockConfig {
    uint32_t hz,max_steps;
    bool operator==(const ClockConfig&) const = default;
};

class Clock {
public:
    struct Snapshot {
        uint32_t hz,max_steps;
        double backlog_ms,dropped_ms;
    };

    Clock(uint32_t hz,uint32_t max_steps){
        if(!apply_config({hz,max_steps}))throw std::invalid_argument("模拟频率和追帧数必须为正");
    }

    [[nodiscard]] ClockConfig config() const noexcept {return {state_.hz,state_.max_steps};}

    [[nodiscard]] bool validate_config(const ClockConfig& config) const noexcept {
        // 保留已累计的毫秒数。余量达到新步长时拒绝调频，确保快照仍可恢复。
        return config.hz&&config.max_steps&&state_.backlog_ms<1000.0/config.hz;
    }

    [[nodiscard]] bool apply_config(ClockConfig config) noexcept {
        if(!validate_config(config))return false;
        state_.hz=config.hz;
        state_.max_steps=config.max_steps;
        step_ms_=1000.0/config.hz;
        return true;
    }

    // 每次推进只产生一份完整结果，逻辑 tick 和实际执行顺序由宿主管理。
    Frame advance(double elapsed_ms) noexcept {
        if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return {0,0,state_.backlog_ms,0};
        const double total=state_.backlog_ms+elapsed_ms;
        const double cap=step_ms_*state_.max_steps;
        if(total>=cap){
            state_.backlog_ms=0;
            state_.dropped_ms=total-cap;
            return {elapsed_ms,state_.max_steps,0,state_.dropped_ms};
        }

        // 容忍非整毫秒步长在整数步边界的浮点误差。
        const auto steps=static_cast<uint32_t>(std::min<double>(state_.max_steps,total/step_ms_+1e-10));
        state_.backlog_ms=std::max(0.0,total-steps*step_ms_);
        state_.dropped_ms=0;
        return {elapsed_ms,steps,state_.backlog_ms,0};
    }

    Snapshot capture() const noexcept {return state_;}

    bool restore(Snapshot snapshot) noexcept {
        if(snapshot.hz!=state_.hz||snapshot.max_steps!=state_.max_steps||
           !std::isfinite(snapshot.backlog_ms)||snapshot.backlog_ms<0||snapshot.backlog_ms>=step_ms_||
           !std::isfinite(snapshot.dropped_ms)||snapshot.dropped_ms<0||
           (snapshot.dropped_ms>0&&snapshot.backlog_ms!=0))return false;
        state_=snapshot;
        return true;
    }

    void reset() noexcept {state_.backlog_ms=state_.dropped_ms=0;}

private:
    Snapshot state_{};
    double step_ms_;
};
}
