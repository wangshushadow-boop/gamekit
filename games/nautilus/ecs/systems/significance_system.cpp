#include "nautilus/core/timing.hpp"
#include "nautilus/ecs/systems/significance_system.hpp"
#include "nautilus/rules/config_document.hpp"
#include <cmath>
#include <stdexcept>
namespace nautilus {
LodConfig load_lod_config(const std::filesystem::path& root){
    const auto n=load_section(root,"runtime.significance");
    if(!n.IsMap()||n.size()!=3||n["schema_version"].as<uint32_t>()!=1)throw std::runtime_error("LOD 配置格式");
    const auto ai=n["simulation"],anim=n["animation"];
    if(!ai.IsMap()||ai.size()!=12||!anim.IsMap()||anim.size()!=7)throw std::runtime_error("LOD 配置字段");
    const auto number=[](const YAML::Node& row,const char* key){
        const auto x=row[key].as<double>();
        if(!std::isfinite(x)||x<0||x>100000)throw std::runtime_error("LOD 数值非法");return x;
    };
    const auto hz=[](const YAML::Node& row,const char* key){
        const auto x=row[key].as<uint32_t>();
        if(!x||simulation_hz%x)throw std::runtime_error("模拟 LOD 频率须整除固定步频率");return x;
    };
    LodConfig c;
    c.enabled=ai["enabled"].as<bool>();c.near_m=number(ai,"near_m");c.far_m=number(ai,"far_m");c.hysteresis_m=number(ai,"hysteresis_m");
    c.near_decision_hz=hz(ai,"near_decision_hz");c.near_perception_hz=hz(ai,"near_perception_hz");
    c.far_decision_hz=hz(ai,"far_decision_hz");c.far_perception_hz=hz(ai,"far_perception_hz");c.far_motion_hz=hz(ai,"far_motion_hz");
    c.max_far_updates=ai["max_far_updates"].as<uint32_t>();c.max_defer_steps=ai["max_defer_steps"].as<uint32_t>();c.ai_budget_ms=number(ai,"budget_ms");
    c.animation_enabled=anim["enabled"].as<bool>();c.animation_near_m=number(anim,"near_m");c.animation_far_m=number(anim,"far_m");
    c.animation_hysteresis_m=number(anim,"hysteresis_m");c.animation_budget_ms=number(anim,"budget_ms");
    c.animation_near_hz=anim["near_hz"].as<uint32_t>();c.animation_far_hz=anim["far_hz"].as<uint32_t>();
    try{
        (void)gamekit::significance::DistanceBands(c.near_m,c.far_m,c.hysteresis_m);
        (void)gamekit::significance::DistanceBands(c.animation_near_m,c.animation_far_m,c.animation_hysteresis_m);
    }catch(const std::invalid_argument&){
        throw std::runtime_error("LOD 频率、距离或预算非法");
    }
    if(c.near_perception_hz>c.near_decision_hz||
       c.far_perception_hz>c.far_decision_hz||c.far_decision_hz>c.far_motion_hz||!c.max_far_updates||
       c.max_defer_steps<simulation_hz/c.far_motion_hz||c.max_defer_steps>simulation_hz||
       !c.animation_far_hz||c.animation_near_hz<c.animation_far_hz||c.animation_near_hz>60)
        throw std::runtime_error("LOD 频率、距离或预算非法");
    return c;
}
gamekit::significance::DistanceBands SignificanceSystem::thresholds(double critical_m)const{
    return {config_.near_m,config_.far_m,config_.hysteresis_m,critical_m};
}
uint8_t SignificanceSystem::classify(double distance_m,const gamekit::significance::DistanceBands& bands,
                                     uint8_t previous,bool forced)const noexcept{
    const auto level=static_cast<gamekit::significance::Level>(previous);
    return static_cast<uint8_t>(bands.classify(distance_m,level,!config_.enabled||forced));
}
}
