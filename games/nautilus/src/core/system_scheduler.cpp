#include "nautilus/core/system_scheduler.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <stdexcept>
namespace nautilus {
PerformanceConfig load_performance_config(const std::filesystem::path& path){
    const auto n=YAML::LoadFile(path.string());
    if(!n.IsMap()||n.size()!=9||n["schema_version"].as<uint32_t>()!=1)throw std::runtime_error("性能配置格式非法");
    PerformanceConfig c{n["spatial_index"].as<bool>(),n["staggered_ai"].as<bool>(),n["dirty_obstacles"].as<bool>(),
        n["decision_hz"].as<uint32_t>(),n["perception_hz"].as<uint32_t>(),n["cell_m"].as<double>(),n["cache_weather"].as<bool>(),n["active_cooldowns"].as<bool>()};
    if(!c.decision_hz||!c.perception_hz||simulation_hz%c.decision_hz||simulation_hz%c.perception_hz||c.perception_hz>c.decision_hz||
       !std::isfinite(c.cell_m)||c.cell_m<.25||c.cell_m>1000)throw std::runtime_error("性能频率或网格非法");
    return c;
}
}
