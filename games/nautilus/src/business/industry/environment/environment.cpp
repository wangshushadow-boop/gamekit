#include "nautilus/business/industry/environment.hpp"
#include "nautilus/core/timing.hpp"
#include <array>
#include <cmath>
#include <span>
#include <stdexcept>

namespace nautilus {
namespace {
gamekit::weather::Climate make_climate(const ClimateTemplate& c){
    // 按配置顺序抽取，晴天和沙尘偏向旱季。
    std::array<gamekit::weather::WeatherRule,NAUTILUS_STORM+1> rules{};
    uint32_t seen=0;
    for(size_t i=0;i<c.weather.size();++i){
        const auto& r=c.weather[i];
        if(r.type>NAUTILUS_STORM||(seen&(1u<<r.type)))throw std::invalid_argument("气候天气类型");
        seen|=1u<<r.type;
        if(!(r.plant_growth_multiplier>=0&&r.plant_growth_multiplier<=4))
            throw std::invalid_argument("植物生长倍率");
        rules.at(i)={r.type,r.weight,r.duration_min_s,r.duration_max_s,r.wind_mps,r.humidity,
            r.type==NAUTILUS_CLEAR || r.type==NAUTILUS_SAND};
    }
    return {c.day_length_s,c.temperature_min_c,c.temperature_max_c,std::span(rules).first(c.weather.size())};
}
}
WeatherSchedule::WeatherSchedule(const ClimateTemplate& c,uint32_t seed,uint64_t id)
    :planet_id_(id),schedule_(make_climate(c),id^uint64_t(seed),simulation_hz){
    if(!id)throw std::invalid_argument("天气必须绑定星球");
    for(const auto& r:c.weather)effects_.at(r.type)={r.plant_growth_multiplier,r.animals_hide};
}
void WeatherSchedule::apply_config(const ClimateTemplate& c){
    if(!schedule_.apply_config(make_climate(c)))throw std::invalid_argument("气候规则");
    for(const auto& r:c.weather)effects_.at(r.type)={r.plant_growth_multiplier,r.animals_hide};
}
WeatherFrame WeatherSchedule::at(uint64_t tick)const noexcept{
    const auto w=schedule_.at(tick);
    const auto& effects=effects_[w.type];
    return {{w.temperature_c,w.wind_mps,w.humidity,w.remaining_s,w.day_fraction,w.type,static_cast<float>(w.seasonal_moisture)},
        effects.plant_growth_multiplier,effects.animals_hide};
}
WeatherFrame weather_at(const ClimateTemplate& c,uint32_t seed,uint64_t id,uint64_t tick){
    return WeatherSchedule(c,seed,id).at(tick);
}

namespace business::industry::environment {
namespace {
bool valid_multiplier(double value)noexcept{
    return std::isfinite(value)&&value>=0;
}
}

bool animals_seek_shelter(const WeatherFrame& weather)noexcept{
    return weather.state.day_fraction<.22||weather.state.day_fraction>.78||weather.animals_hide;
}

gamekit::growth::Interval plant_growth(const WeatherFrame& weather,double elapsed_s,
                                      double water_multiplier,double soil_multiplier)noexcept{
    return {elapsed_s,weather.plant_growth_multiplier*water_multiplier*soil_multiplier};
}

std::optional<EnvironmentSample> sample_environment(
    const WeatherSchedule& planet,SurfaceRegion region,TickInterval interval,
    const ExposureProfile& profile)noexcept{
    const auto [begin,end]=interval;
    if(begin>end||!valid_unit(region.up)||!valid_multiplier(region.gravity_mps2)||
       !valid_multiplier(region.water_multiplier)||!valid_multiplier(region.soil_multiplier)||
       !valid_multiplier(profile.temperature_multiplier)||!valid_multiplier(profile.humidity_multiplier))
        return std::nullopt;

    EnvironmentSample sample{planet.planet_id(),{},gamekit::math::surface_meters(region.up,-region.gravity_mps2)};
    sample.need=profile.need;
    const auto elapsed=end-begin;
    double growth_sum=0;
    // 零时长也校验耐受范围和需求初值，返回当前读数。每个模拟步使用步末天气。
    auto tick=begin;
    do{
        if(tick<end)++tick;
        sample.weather=planet.at(tick);
        const auto& state=sample.weather.state;
        const double dt=elapsed?motion_step_s:0;
        const gamekit::environment::Interval temperatures[]{{state.temperature_c,dt}};
        const gamekit::environment::Interval humidities[]{{state.humidity,dt}};
        const auto temperature=gamekit::environment::calculate_exposure(profile.temperature_c,temperatures);
        const auto humidity=gamekit::environment::calculate_exposure(profile.humidity,humidities);
        if(!temperature||!humidity)return std::nullopt;
        sample.temperature_exposure.below+=temperature->below;
        sample.temperature_exposure.above+=temperature->above;
        sample.humidity_exposure.below+=humidity->below;
        sample.humidity_exposure.above+=humidity->above;

        const bool thermal=state.temperature_c<profile.temperature_c.minimum||state.temperature_c>profile.temperature_c.maximum;
        const bool damp_or_dry=state.humidity<profile.humidity.minimum||state.humidity>profile.humidity.maximum;
        const auto change=thermal||damp_or_dry?profile.change_per_exposed_tick:profile.change_per_safe_tick;
        const auto need=gamekit::needs::advance(sample.need,profile.need_bounds,change,elapsed?1:0);
        if(!need)return std::nullopt;
        sample.need=*need;

        auto growth=plant_growth(sample.weather,dt,region.water_multiplier,region.soil_multiplier);
        if(thermal)growth.multiplier*=profile.temperature_multiplier;
        if(damp_or_dry)growth.multiplier*=profile.humidity_multiplier;
        growth_sum+=growth.multiplier;
    }while(tick<end);
    if(!std::isfinite(growth_sum)||!std::isfinite(sample.temperature_exposure.below)||
       !std::isfinite(sample.temperature_exposure.above)||!std::isfinite(sample.humidity_exposure.below)||
       !std::isfinite(sample.humidity_exposure.above))return std::nullopt;
    // 生长只扣减剩余秒数，等长固定步的平均倍率可用于一次结算。
    sample.growth={elapsed*motion_step_s,elapsed?growth_sum/elapsed:growth_sum};
    return sample;
}
} // namespace business::industry::environment
} // namespace nautilus
