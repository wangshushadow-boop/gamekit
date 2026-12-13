#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace gamekit::weather {

struct WeatherRule {
    std::uint32_t type, weight, duration_min_s, duration_max_s;
    double wind_mps, humidity;
    bool dry;
};

struct Climate {
    double day_length_s, temperature_min_c, temperature_max_c;
    std::span<const WeatherRule> weather;
};

struct WeatherFrame {
    double temperature_c, wind_mps, humidity, remaining_s, day_fraction;
    std::uint32_t type;
    double seasonal_moisture;
    bool operator==(const WeatherFrame&) const = default;
};

class WeatherSchedule {
public:
    // 构造完成后不再借用气候规则。tick 为宿主提供的绝对模拟步数。
    WeatherSchedule(Climate climate, std::uint64_t seed, std::uint32_t ticks_per_second);
    WeatherFrame at(std::uint64_t tick) const noexcept;

private:
    struct Period {
        std::uint32_t type, duration_s;
        double wind_mps, humidity;
    };
    std::array<Period, 32> periods_{};
    std::uint64_t cycle_ticks_ = 0;
    std::uint32_t ticks_per_second_;
    double step_s_, day_length_s_, temperature_min_c_, temperature_max_c_;
    double phase_, day_offset_;
};

} // namespace gamekit::weather
