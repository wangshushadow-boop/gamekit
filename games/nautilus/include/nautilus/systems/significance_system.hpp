#pragma once
#include "gamekit/significance/significance.hpp"
#include <cstdint>
#include <filesystem>
namespace nautilus {
// 模拟分级只依赖业务空间与交互；相机可见性只用于客户端表现。
struct LodConfig {
    bool enabled=true;
    double near_m=30,far_m=70,hysteresis_m=5;
    uint32_t near_decision_hz=5,near_perception_hz=2,far_decision_hz=1,far_perception_hz=1,far_motion_hz=10;
    uint32_t max_far_updates=64,max_defer_steps=10;
    double ai_budget_ms=.5;
    bool animation_enabled=true;
    double animation_near_m=15,animation_far_m=45,animation_hysteresis_m=3,animation_budget_ms=1.5;
    uint32_t animation_near_hz=30,animation_far_hz=10;
};
LodConfig load_lod_config(const std::filesystem::path& path);
class SignificanceSystem {
public:
    explicit SignificanceSystem(LodConfig config={}):config_(config){}
    gamekit::significance::DistanceBands thresholds(double critical_m) const;
    uint8_t classify(double distance_m,const gamekit::significance::DistanceBands& thresholds,
                     uint8_t previous,bool forced) const noexcept;
    const LodConfig& config()const noexcept{return config_;}
private:
    LodConfig config_;
};
}
