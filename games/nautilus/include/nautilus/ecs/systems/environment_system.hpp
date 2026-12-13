#pragma once
#include "nautilus/business/industry/environment.hpp"
#include <utility>
#include "nautilus/core/system_scheduler.hpp"
namespace nautilus {
// 星球环境时间与天气采样；只依赖确定性气候配置和调度选项。
class EnvironmentSystem {
public:
    EnvironmentSystem(const ClimateTemplate& climate,uint32_t seed,uint64_t planet_id,
        const SystemScheduler& scheduler)
        :scheduler_(scheduler),seed_(seed),climate_(climate),
         schedule_(climate_,seed,planet_id){}
    void set_time(uint64_t tick)noexcept{
        tick_=tick;
        frame_=scheduler_.config().cache_weather?schedule_.at(tick):weather_at(climate_,seed_,schedule_.planet_id(),tick);
    }
    void set_climate(ClimateTemplate climate){
        schedule_.apply_config(climate);
        climate_=std::move(climate);
        set_time(tick_);
    }
    // 战斗事件借用稳定的时钟引用。
    const uint64_t& tick()const noexcept{return tick_;}
    const WeatherFrame& frame()const noexcept{return frame_;}
    WeatherFrame forecast(uint64_t tick)const noexcept{return schedule_.at(tick);}
    gamekit::growth::Interval plant_growth(double elapsed_s)const noexcept{
        return business::industry::environment::plant_growth(frame_,elapsed_s);
    }
    auto sample_environment(business::industry::environment::SurfaceRegion region,
        business::industry::environment::TickInterval interval,
        const business::industry::environment::ExposureProfile& profile)const noexcept{
        return business::industry::environment::sample_environment(schedule_,region,interval,profile);
    }
private:
    const SystemScheduler& scheduler_;
    uint32_t seed_;
    ClimateTemplate climate_;
    WeatherSchedule schedule_;
    WeatherFrame frame_{};
    uint64_t tick_=0;
};
}
