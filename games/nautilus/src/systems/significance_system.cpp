#include "nautilus/systems/significance_system.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <algorithm>
#include <numbers>
#include <stdexcept>
namespace nautilus {
LodConfig load_lod_config(const std::filesystem::path& path){
    const auto n=YAML::LoadFile(path.string());
    if(!n.IsMap()||n.size()!=3||n["schema_version"].as<uint32_t>()!=1)throw std::runtime_error("LOD 配置格式");
    const auto ai=n["simulation"],anim=n["animation"];
    if(!ai.IsMap()||ai.size()!=12||!anim.IsMap()||anim.size()!=7)throw std::runtime_error("LOD 配置字段");
    const auto number=[](const YAML::Node& row,const char* key){
        const auto x=row[key].as<double>();
        if(!std::isfinite(x)||x<0||x>100000)throw std::runtime_error("LOD 数值非法");return x;
    };
    const auto hz=[](const YAML::Node& row,const char* key){
        const auto x=row[key].as<uint32_t>();
        if(!x||50%x)throw std::runtime_error("模拟 LOD 频率须整除 50");return x;
    };
    LodConfig c;
    c.enabled=ai["enabled"].as<bool>();c.near_m=number(ai,"near_m");c.far_m=number(ai,"far_m");c.hysteresis_m=number(ai,"hysteresis_m");
    c.near_decision_hz=hz(ai,"near_decision_hz");c.near_perception_hz=hz(ai,"near_perception_hz");
    c.far_decision_hz=hz(ai,"far_decision_hz");c.far_perception_hz=hz(ai,"far_perception_hz");c.far_motion_hz=hz(ai,"far_motion_hz");
    c.max_far_updates=ai["max_far_updates"].as<uint32_t>();c.max_defer_steps=ai["max_defer_steps"].as<uint32_t>();c.ai_budget_ms=number(ai,"budget_ms");
    c.animation_enabled=anim["enabled"].as<bool>();c.animation_near_m=number(anim,"near_m");c.animation_far_m=number(anim,"far_m");
    c.animation_hysteresis_m=number(anim,"hysteresis_m");c.animation_budget_ms=number(anim,"budget_ms");
    c.animation_near_hz=anim["near_hz"].as<uint32_t>();c.animation_far_hz=anim["far_hz"].as<uint32_t>();
    if(c.near_m<=0||c.far_m<=c.near_m+c.hysteresis_m||c.near_perception_hz>c.near_decision_hz||
       c.far_perception_hz>c.far_decision_hz||c.far_decision_hz>c.far_motion_hz||!c.max_far_updates||
       c.max_defer_steps<50/c.far_motion_hz||c.max_defer_steps>50||
       c.animation_near_m<=0||c.animation_far_m<=c.animation_near_m+c.animation_hysteresis_m||
       !c.animation_far_hz||c.animation_near_hz<c.animation_far_hz||c.animation_near_hz>60)
        throw std::runtime_error("LOD 频率、距离或预算非法");
    return c;
}
LodThresholds SignificanceSystem::thresholds(double radius,double critical_m)const noexcept{
    // 每固定步只转换四次边界，角色遍历仅做平方距离比较。
    const auto squared=[&](double m){
        const double chord=2*radius*std::sin(std::min(m/radius,std::numbers::pi)*.5);
        return chord*chord;
    };
    const double near=std::max(config_.near_m,critical_m);
    const double far=std::max(config_.far_m,near+config_.hysteresis_m);
    return {squared(near),squared(near+config_.hysteresis_m),squared(far),squared(far+config_.hysteresis_m),radius*radius};
}
uint8_t SignificanceSystem::classify(Vec3 player,Vec3 actor,const LodThresholds& t,uint8_t previous,bool forced)const noexcept{
    if(!config_.enabled||forced)return 0;
    const Vec3 delta{player.x-actor.x,player.y-actor.y,player.z-actor.z};
    const double chord2=dot(delta,delta)*t.radius2;
    if(chord2<=(previous==0?t.near_exit2:t.near_enter2))return 0;
    if(chord2<=(previous<=1?t.far_exit2:t.far_enter2))return 1;
    return 2;
}
}
