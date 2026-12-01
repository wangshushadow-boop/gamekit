#pragma once
#include "nautilus_api.h"
#include <filesystem>
#include <vector>
namespace nautilus {
struct WeatherRule {
    uint32_t type,weight,duration_min_s,duration_max_s;
    double wind_mps,humidity,plant_growth_multiplier;
    bool animals_hide;
};
struct ClimateTemplate {
    double day_length_s,temperature_min_c,temperature_max_c;
    std::vector<WeatherRule> weather;
};
struct WeatherFrame {
    nautilus_weather_state state{};
    double plant_growth_multiplier=1;
    bool animals_hide=false;
};
ClimateTemplate load_climate(const std::filesystem::path& path);
ClimateTemplate load_planet_climate(const std::filesystem::path& root,uint32_t style);
// 有界确定性天气序列；无需推进不活跃星球。
WeatherFrame weather_at(const ClimateTemplate&,uint32_t seed,uint64_t planet_id,uint64_t tick) noexcept;
}
