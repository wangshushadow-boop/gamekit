#pragma once
#include "gamekit/simulation/scheduler.hpp"
#include "nautilus/core/timing.hpp"
#include <cstdint>
#include <filesystem>
namespace nautilus {
struct PerformanceConfig {
    bool spatial_index=true,staggered_ai=true,dirty_obstacles=true;
    uint32_t decision_hz=10,perception_hz=5;
    double cell_m=4;
    bool cache_weather=true,active_cooldowns=true;
};
PerformanceConfig load_performance_config(const std::filesystem::path& root);
class SystemScheduler {
public:
    explicit SystemScheduler(PerformanceConfig c={}):config_(c){}
    // 按实例实际步和稳定实体编号错峰。预算跳过时隙后，最多补一次当前决策或感知。
    bool due(uint64_t scene_tick,uint64_t actor_id,uint32_t hz,uint64_t last_tick=0)const noexcept{
        if(last_tick&&scene_tick<=last_tick)return false;
        if(!config_.staggered_ai||gamekit::simulation::due(scene_tick,actor_id,simulation_hz,hz))return true;
        return last_tick&&scene_tick-last_tick>=simulation_hz/hz;
    }
    const PerformanceConfig& config()const noexcept{return config_;}
private:
    PerformanceConfig config_;
};
}
