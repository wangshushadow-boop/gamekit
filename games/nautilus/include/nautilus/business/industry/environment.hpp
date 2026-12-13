#pragma once

#include "gamekit/environment/environment.hpp"
#include "gamekit/growth/growth.hpp"
#include "gamekit/needs/needs.hpp"
#include "nautilus/geometry.hpp"
#include "nautilus/weather.hpp"
#include <optional>

namespace nautilus::business::industry::environment {

// 球面单位方向指向星球外侧。区间内使用同一地区已发布的水土条件。
struct SurfaceRegion {
    Vec3 up;
    double gravity_mps2;
    double water_multiplier=1,soil_multiplier=1;
};

struct TickInterval {
    uint64_t begin_tick,end_tick;
};

// 角色或作物给出耐受范围和超出范围时的生长倍率。需求值由调用方保存。
struct ExposureProfile {
    gamekit::environment::SafeRange temperature_c,humidity;
    double temperature_multiplier=1,humidity_multiplier=1;
    gamekit::needs::Bounds need_bounds{};
    int32_t need=0,change_per_safe_tick=0,change_per_exposed_tick=0;
};

struct EnvironmentSample {
    uint64_t planet_id;
    WeatherFrame weather;
    Vec3 gravity_mps2;
    gamekit::environment::Exposure temperature_exposure{},humidity_exposure{};
    gamekit::growth::Interval growth{};
    int32_t need=0;
};

// 与地表固定步一致，按 (begin_tick, end_tick] 逐步累计，天气取末步。
[[nodiscard]] std::optional<EnvironmentSample> sample_environment(
    const WeatherSchedule& planet,SurfaceRegion region,TickInterval interval,
    const ExposureProfile& profile)noexcept;

[[nodiscard]] bool animals_seek_shelter(const WeatherFrame& weather)noexcept;
[[nodiscard]] gamekit::growth::Interval plant_growth(
    const WeatherFrame& weather,double elapsed_s,double water_multiplier=1,double soil_multiplier=1)noexcept;

} // namespace nautilus::business::industry::environment
