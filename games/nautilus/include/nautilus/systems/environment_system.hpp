#pragma once
#include "nautilus/weather.hpp"
#include <utility>
#include "nautilus/core/system_scheduler.hpp"
namespace nautilus {
// 星球环境时间与天气采样；只依赖确定性气候配置和调度选项。
class EnvironmentSystem {
public:
    EnvironmentSystem(const std::filesystem::path& root,uint32_t style,uint32_t seed,uint64_t planet_id,
        const SystemScheduler& scheduler)
        :scheduler_(scheduler),seed_(seed),planet_id_(planet_id),climate_(load_planet_climate(root,style)),
         schedule_(climate_,seed,planet_id){}
    void set_time(uint64_t tick)noexcept{
        tick_=tick;
        frame_=scheduler_.config().cache_weather?schedule_.at(tick):weather_at(climate_,seed_,planet_id_,tick);
    }
    void set_climate(ClimateTemplate climate){
        WeatherSchedule schedule(climate,seed_,planet_id_);
        climate_=std::move(climate);schedule_=std::move(schedule);set_time(tick_);
    }
    // 战斗事件借用稳定的时钟引用。
    const uint64_t& tick()const noexcept{return tick_;}
    const WeatherFrame& frame()const noexcept{return frame_;}
private:
    const SystemScheduler& scheduler_;
    uint32_t seed_;
    uint64_t planet_id_;
    ClimateTemplate climate_;
    WeatherSchedule schedule_;
    WeatherFrame frame_{};
    uint64_t tick_=0;
};
}
