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
    PerformanceConfig c{spatial["spatial_index"].as<bool>(),n["staggered_ai"].as<bool>(),n["dirty_obstacles"].as<bool>(),
        n["decision_hz"].as<uint32_t>(),n["perception_hz"].as<uint32_t>(),spatial["cell_m"].as<double>(),n["cache_weather"].as<bool>(),n["active_cooldowns"].as<bool>()};
    if(!c.decision_hz||!c.perception_hz||simulation_hz%c.decision_hz||simulation_hz%c.perception_hz||c.perception_hz>c.decision_hz||
       !std::isfinite(c.cell_m)||c.cell_m<.25||c.cell_m>1000)throw std::runtime_error("性能频率或网格非法");
    return c;
}
}
