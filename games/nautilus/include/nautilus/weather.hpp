#pragma once
#include "nautilus_api.h"
#include "gamekit/weather/weather.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <array>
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
std::map<std::string,ClimateTemplate> load_climates(const std::filesystem::path& root);
// 调参仅更新天气周期和玩法效果，保留原星球种子和时钟频率。
class WeatherSchedule {
public:
    WeatherSchedule(const ClimateTemplate& climate,uint32_t seed,uint64_t planet_id);
    uint64_t planet_id()const noexcept{return planet_id_;}
    void apply_config(const ClimateTemplate& climate);
    WeatherFrame at(uint64_t tick)const noexcept;
private:
    struct Effects {
        double plant_growth_multiplier;
        bool animals_hide;
    };
    uint64_t planet_id_;
    gamekit::weather::WeatherSchedule schedule_;
    std::array<Effects,NAUTILUS_STORM+1> effects_{};
};
// 有界确定性天气序列；无需推进不活跃星球。
WeatherFrame weather_at(const ClimateTemplate&,uint32_t seed,uint64_t planet_id,uint64_t tick);
}
