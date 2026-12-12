#pragma once
#include "gamekit/simulation/scheduler.hpp"
#include "nautilus/core/timing.hpp"
#include <cstdint>
#include <filesystem>
namespace nautilus {
// 基础频率由游戏指定，按实例 ID 错峰。
struct PerformanceConfig {
    bool spatial_index=true,staggered_ai=true,dirty_obstacles=true;
    uint32_t decision_hz=10,perception_hz=5;
    double cell_m=4;
    bool cache_weather=true,active_cooldowns=true;
};
PerformanceConfig load_performance_config(const std::filesystem::path& path);
class SystemScheduler {
public:
    explicit SystemScheduler(PerformanceConfig c={}):config_(c){}
    bool due(uint64_t tick,uint64_t id,uint32_t hz) const noexcept{
        return !config_.staggered_ai||gamekit::simulation::due(tick,id,simulation_hz,hz);
    }
    bool decision(uint64_t tick,uint64_t id)const noexcept{return due(tick,id,config_.decision_hz);}
    bool perception(uint64_t tick,uint64_t id)const noexcept{return due(tick,id,config_.perception_hz);}
    const PerformanceConfig& config()const noexcept{return config_;}
private:
    PerformanceConfig config_;
};
}
