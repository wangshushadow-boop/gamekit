#include "nautilus/core/system_scheduler.hpp"
#include "nautilus/rules/config_document.hpp"
#include <cmath>
#include <stdexcept>
namespace nautilus {
PerformanceConfig load_performance_config(const std::filesystem::path& root){
    const auto n=load_section(root,"runtime.simulation");
    const auto spatial=load_section(root,"motion.spatial");
    if(!n.IsMap()||n.size()!=7||n["schema_version"].as<uint32_t>()!=1)throw std::runtime_error("调度配置格式非法");
    if(!spatial.IsMap()||spatial.size()!=2)throw std::runtime_error("空间索引配置格式非法");
    // 游戏配置约定固定的整步周期，感知不能比决策更频繁。
    const auto rate=[&](const char* key){
        const auto hz=n[key].as<uint32_t>();
        if(!hz||simulation_hz%hz)throw std::runtime_error("AI 频率必须为整除固定步频率的正整数");
        return hz;
    };
    PerformanceConfig c{
        .spatial_index=spatial["spatial_index"].as<bool>(),
        .staggered_ai=n["staggered_ai"].as<bool>(),
        .dirty_obstacles=n["dirty_obstacles"].as<bool>(),
        .decision_hz=rate("decision_hz"),
        .perception_hz=rate("perception_hz"),
        .cell_m=spatial["cell_m"].as<double>(),
        .cache_weather=n["cache_weather"].as<bool>(),
        .active_cooldowns=n["active_cooldowns"].as<bool>()
    };
    if(c.perception_hz>c.decision_hz)throw std::runtime_error("AI 感知频率超过决策频率");
    if(!std::isfinite(c.cell_m)||c.cell_m<.25||c.cell_m>1000)throw std::runtime_error("空间网格尺寸非法");
    return c;
}
}
