#include "gamekit/growth/growth.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>

namespace gamekit::growth {
namespace {
void check_remaining(double remaining_s) {
    if (!std::isfinite(remaining_s) || remaining_s < 0)
        throw std::invalid_argument("Invalid remaining growth time");
}

double apply_interval(double remaining_s, Interval interval) {
    if (!std::isfinite(interval.elapsed_s) || interval.elapsed_s < 0 ||
        !std::isfinite(interval.multiplier) || interval.multiplier < 0)
        throw std::invalid_argument("Invalid growth interval");
    // 极长的离线时段可能使乘积溢出，此时必然已经成熟。
    if (interval.elapsed_s > 1 && interval.multiplier > std::numeric_limits<double>::max() / interval.elapsed_s)
        return 0;
    return std::max(0., remaining_s - interval.elapsed_s * interval.multiplier);
}
} // namespace

double advance(double remaining_s, Interval interval) {
    check_remaining(remaining_s);
    return apply_interval(remaining_s, interval);
}

double advance_segments(double remaining_s, std::span<const Interval> intervals) {
    check_remaining(remaining_s);
    for (auto interval : intervals) remaining_s = apply_interval(remaining_s, interval);
    return remaining_s;
}

Cycle::Cycle(double duration_s, std::span<const double> stage_starts_s) : duration_s_(duration_s) {
    if (!std::isfinite(duration_s) || duration_s <= 0)
        throw std::invalid_argument("Invalid growth duration");
    thresholds_s_.reserve(stage_starts_s.size());
    double previous = duration_s;
    for (double start : stage_starts_s) {
        if (!(start > 0 && start < duration_s && duration_s - start < previous))
            throw std::invalid_argument("Invalid growth stage boundary");
        previous = duration_s - start;
        thresholds_s_.push_back(previous);
    }
}

bool Cycle::valid(double remaining_s) const noexcept {
    return remaining_s >= 0 && remaining_s <= duration_s_;
}

Progress Cycle::progress(double remaining_s) const {
    if (!valid(remaining_s)) throw std::invalid_argument("Growth time outside cycle");
    if (remaining_s == 0) return {thresholds_s_.size() + 1, 1., true};
    // 直接比较剩余秒数，避免把接近阈值的进度舍入到下一阶段。
    const auto next = std::upper_bound(thresholds_s_.begin(), thresholds_s_.end(), remaining_s, std::greater<>{});
    const auto stage = static_cast<std::size_t>(next - thresholds_s_.begin());
    return {stage, (duration_s_ - remaining_s) / duration_s_, false};
}

std::optional<double> Cycle::after_harvest(double remaining_s, std::size_t from_stage) const {
    // 上一轮可能采用更长的周期。新周期只在采集完成后生效。
    check_remaining(remaining_s);
    if (from_stage > thresholds_s_.size()) throw std::invalid_argument("Invalid regrowth stage");
    if (remaining_s != 0) return std::nullopt;
    return from_stage == 0 ? duration_s_ : thresholds_s_[from_stage - 1];
}

} // namespace gamekit::growth
