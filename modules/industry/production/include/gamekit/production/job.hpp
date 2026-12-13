#pragma once

#include "plan.hpp"

namespace gamekit::production {
struct Config {
    double speed = 1; // 相对入队时冻结计划的速度倍率
    bool operator==(const Config&) const = default;
};

struct ProductionJob {
    JobId job_id = 0;
    std::uint64_t initiator = 0; // 宿主标识，0 可用于自动生产
    std::uint64_t revision = 1;
    Milliseconds started_at_ms = 0;
    ProductionPlan plan;
    Config config{};
    // 上次调速时已用的实际时间和折合原计划的已完成工作量。
    Milliseconds elapsed_ms = 0;
    long double completed_ms = 0;

    bool valid() const noexcept;
    Milliseconds ready_at_ms() const noexcept;
    JobState state(Milliseconds now) const noexcept {
        if (now < started_at_ms) return JobState::queued;
        return now < ready_at_ms() ? JobState::running : JobState::ready;
    }
    Milliseconds remaining_ms(Milliseconds now) const noexcept {
        return now >= ready_at_ms() ? 0 : ready_at_ms() - now;
    }
    double progress(Milliseconds now) const noexcept;
    bool operator==(const ProductionJob&) const = default;
};
}
