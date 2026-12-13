#include "gamekit/growth/growth.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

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

Cycle::Cycle(double duration_s, std::span<const double> stage_starts_s)
    : config_{duration_s, {stage_starts_s.begin(), stage_starts_s.end()}} {
    if (!validate_config(config_)) throw std::invalid_argument("Invalid growth cycle");
}

bool Cycle::validate_config(const CycleConfig& config, std::span<const double> remaining_s) const noexcept {
    if (!std::isfinite(config.duration_s) || config.duration_s <= 0) return false;
    double previous = config.duration_s;
    for (double start : config.stage_starts_s) {
        if (!(start > 0 && start < config.duration_s)) return false;
        const double threshold = config.duration_s - start;
        if (threshold >= previous) return false;
        previous = threshold;
    }
    for (double remaining : remaining_s) {
        if (!valid(remaining)) return false;
    }
    return true;
}

bool Cycle::apply_config(CycleConfig config, std::span<double> remaining_s) noexcept {
    if (!validate_config(config, remaining_s)) return false;
    if (config.duration_s != duration_s()) {
        const double scale = config.duration_s / duration_s();
        for (double& remaining : remaining_s) {
            if (remaining == 0) continue;
            // 周期差距过大时，改用剩余比例避免倍率溢出。
            const double scaled = std::isnormal(scale) ? remaining * scale
                                                       : (remaining / duration_s()) * config.duration_s;
            // 即使换算结果下溢，未成熟对象也不能提前变为可采集。
            remaining = remaining == duration_s() ? config.duration_s :
                std::clamp(scaled, std::numeric_limits<double>::denorm_min(), config.duration_s);
        }
    }
    config_ = std::move(config);
    return true;
}

bool Cycle::valid(double remaining_s) const noexcept {
    return remaining_s >= 0 && remaining_s <= duration_s();
}

Progress Cycle::progress(double remaining_s) const {
    if (!valid(remaining_s)) throw std::invalid_argument("Growth time outside cycle");
    const auto& starts = config_.stage_starts_s;
    if (remaining_s == 0) return {starts.size() + 1, 1., true};
    // 直接比较剩余秒数，避免把接近阈值的进度舍入到下一阶段。
    const auto next = std::upper_bound(starts.begin(), starts.end(), remaining_s,
        [this](double remaining, double start) { return remaining > duration_s() - start; });
    const auto stage = static_cast<std::size_t>(next - starts.begin());
    return {stage, (duration_s() - remaining_s) / duration_s(), false};
}

std::optional<double> Cycle::after_harvest(double remaining_s, std::size_t from_stage) const {
    // 上一轮可能采用更长的周期。新周期只在采集完成后生效。
    check_remaining(remaining_s);
    if (from_stage > config_.stage_starts_s.size()) throw std::invalid_argument("Invalid regrowth stage");
    if (remaining_s != 0) return std::nullopt;
    return from_stage == 0 ? duration_s() : duration_s() - config_.stage_starts_s[from_stage - 1];
}

} // namespace gamekit::growth
