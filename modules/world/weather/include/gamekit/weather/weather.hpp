#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace gamekit::weather {

struct WeatherRule {
    std::uint32_t type, weight, duration_min_s, duration_max_s;
    double wind_mps, humidity;
    bool dry;
};

struct Climate {
    double day_length_s{}, temperature_min_c{}, temperature_max_c{};
    std::vector<WeatherRule> weather;

    Climate() = default;
    Climate(double day, double low, double high, std::span<const WeatherRule> rules)
        : day_length_s(day), temperature_min_c(low), temperature_max_c(high),
          weather(rules.begin(), rules.end()) {}
};

struct WeatherFrame {
    double temperature_c, wind_mps, humidity, remaining_s, day_fraction;
    std::uint32_t type;
    double seasonal_moisture;
    bool operator==(const WeatherFrame&) const = default;
};

class WeatherSchedule {
public:
    // 调参保留种子和时钟频率，下一次按绝对 tick 查询时使用新周期。
    WeatherSchedule(Climate climate, std::uint64_t seed, std::uint32_t ticks_per_second);
    [[nodiscard]] Climate config() const { return climate_; }
    [[nodiscard]] bool validate_config(const Climate& climate) const;
    [[nodiscard]] bool apply_config(Climate climate);
    WeatherFrame at(std::uint64_t tick) const noexcept;

private:
    struct Period {
        std::uint32_t type, duration_s;
        double wind_mps, humidity;
    };
    struct Cycle {
        std::array<Period, 32> periods{};
        std::uint64_t ticks = 0;
    };
    bool build_cycle(const Climate& climate, Cycle& cycle) const;

    Climate climate_;
    Cycle cycle_;
    std::uint64_t key_;
    std::uint32_t ticks_per_second_;
    double step_s_, phase_, day_offset_;
};

} // namespace gamekit::weather
