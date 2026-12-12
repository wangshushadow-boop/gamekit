#pragma once

#include "plan.hpp"

namespace gamekit::production {
struct ProductionJob {
    JobId job_id = 0;
    std::uint64_t initiator = 0; // 宿主标识，0 可用于自动生产
    std::uint64_t revision = 1;
    Milliseconds started_at_ms = 0;
    ProductionPlan plan;

    bool valid() const noexcept;
    Milliseconds ready_at_ms() const noexcept { return started_at_ms + plan.duration_ms; }
    JobState state(Milliseconds now) const noexcept {
        if (now < started_at_ms) return JobState::queued;
        return now < ready_at_ms() ? JobState::running : JobState::ready;
    }
    Milliseconds remaining_ms(Milliseconds now) const noexcept {
        return now >= ready_at_ms() ? 0 : ready_at_ms() - now;
    }
    double progress(Milliseconds now) const noexcept {
        if (now >= ready_at_ms()) return 1;
        if (now <= started_at_ms) return 0;
        return static_cast<double>(now - started_at_ms) / plan.duration_ms;
    }
    bool operator==(const ProductionJob&) const = default;
};
}
