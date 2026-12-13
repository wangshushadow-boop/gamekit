#include "gamekit/weather/weather.hpp"
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace gamekit::weather {
namespace {

std::uint64_t mix(std::uint64_t x) noexcept {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

double moisture(double position) noexcept {
    return .5 - .5 * std::cos(position * 2 * std::numbers::pi / 8.);
}

bool valid(const Climate& climate) {
    if (climate.weather.empty() || !std::isfinite(climate.day_length_s) || climate.day_length_s < 1 ||
        !std::isfinite(climate.temperature_max_c - climate.temperature_min_c) ||
        climate.temperature_min_c > climate.temperature_max_c)
        return false;
    for (const auto& r : climate.weather) {
        if (!r.weight || !r.duration_min_s || r.duration_min_s > r.duration_max_s ||
            !std::isfinite(r.wind_mps) || r.wind_mps < 0 ||
            !std::isfinite(r.humidity) || r.humidity < 0 || r.humidity > 1)
            return false;
    }
    return true;
}

const WeatherRule* select_rule(std::span<const WeatherRule> rules, double wet, std::uint64_t draw) {
    const auto weight = [wet](const WeatherRule& r) {
        return static_cast<std::uint64_t>(r.weight * (1 + 7 * (r.dry ? 1 - wet : wet)));
    };
    std::uint64_t sum = 0;
    for (const auto& r : rules) {
        const auto w = weight(r);
        if (w > std::numeric_limits<std::uint64_t>::max() - sum) return nullptr;
        sum += w;
    }
    auto pick = draw % sum;
    for (const auto& r : rules) {
        const auto w = weight(r);
        if (pick < w) return &r;
        pick -= w;
    }
    return nullptr;
}

} // namespace

WeatherSchedule::WeatherSchedule(Climate climate, std::uint64_t seed, std::uint32_t ticks_per_second)
    : climate_(std::move(climate)), key_(mix(seed)), ticks_per_second_(ticks_per_second) {
    phase_ = static_cast<double>(mix(key_ ^ 0x5ea50ULL) % 8);
    day_offset_ = static_cast<double>(mix(key_ ^ 0xa11ceULL) % 10000) / 10000.;
    if (!ticks_per_second || !build_cycle(climate_, cycle_))
        throw std::invalid_argument("invalid climate or clock");
    step_s_ = 1. / ticks_per_second;
}

bool WeatherSchedule::build_cycle(const Climate& climate, Cycle& cycle) const {
    if (!valid(climate)) return false;
    for (std::size_t i = 0; i < cycle.periods.size(); ++i) {
        // 每段取两个固定序号，分别决定类型和持续时间。
        const auto* r = select_rule(climate.weather, moisture(i + .5 + phase_), mix(key_ + 2 * i));
        if (!r) return false;
        const auto range = r->duration_max_s - r->duration_min_s + 1;
        const auto duration = r->duration_min_s + static_cast<std::uint32_t>(mix(key_ + 2 * i + 1) % range);
        cycle.periods[i] = {r->type, duration, r->wind_mps, r->humidity};
        const auto ticks = std::uint64_t(duration) * ticks_per_second_;
        if (ticks > std::numeric_limits<std::uint64_t>::max() - cycle.ticks) return false;
        cycle.ticks += ticks;
    }
    return true;
}

bool WeatherSchedule::validate_config(const Climate& climate) const {
    Cycle candidate;
    return build_cycle(climate, candidate);
}

bool WeatherSchedule::apply_config(Climate climate) {
    // 先生成完整周期，权重或总步数溢出时保留原配置和天气表。
    Cycle candidate;
    if (!build_cycle(climate, candidate)) return false;
    climate_ = std::move(climate);
    cycle_ = candidate;
    return true;
}

WeatherFrame WeatherSchedule::at(std::uint64_t tick) const noexcept {
    // 用整数步定位切换边界，段内秒数沿用从周期起点计时的精度。
    const auto position = tick % cycle_.ticks;
    std::uint64_t start_s = 0;
    std::size_t slot = 0;
    while (position >= (start_s + cycle_.periods[slot].duration_s) * ticks_per_second_) {
        start_s += cycle_.periods[slot].duration_s;
        ++slot;
    }
    const auto& p = cycle_.periods[slot];
    const auto elapsed_ticks = position - start_s * ticks_per_second_;
    const double elapsed = elapsed_ticks == 0 ? 0. : static_cast<double>(position) * step_s_ - static_cast<double>(start_s);
    double remaining = p.duration_s - elapsed;
    if (remaining <= 0) {
        // 超大周期末尾的相邻步可能舍入到同一浮点秒数。
        remaining = static_cast<double>(std::uint64_t(p.duration_s) * ticks_per_second_ - elapsed_ticks) * step_s_;
    }
    const double day = std::fmod(static_cast<double>(tick) * step_s_ / climate_.day_length_s + day_offset_, 1.);
    const double warm = .5 + .5 * std::sin((day - .25) * 2 * std::numbers::pi);
    const double temperature = climate_.temperature_min_c + (climate_.temperature_max_c - climate_.temperature_min_c) * warm;
    const double wet = moisture(slot + elapsed / p.duration_s + phase_);
    return {temperature, p.wind_mps, p.humidity, remaining, day, p.type, wet};
}

} // namespace gamekit::weather
