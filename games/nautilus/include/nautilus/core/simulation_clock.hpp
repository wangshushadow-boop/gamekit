#pragma once
#include <cstdint>
namespace nautilus {
// 宿主唯一固定步时钟，场景不根据本地玩家或渲染帧决定推进次数。
class SimulationClock {
public:
    uint32_t accumulate(double elapsed_ms) noexcept;
    void reset() noexcept {accumulator_=0;dropped_=0;}
    double backlog()const noexcept{return accumulator_;}
    double dropped()const noexcept{return dropped_;}
private:
    double accumulator_=0,dropped_=0;
};
struct SceneFrame {double input_ms;uint32_t steps;double backlog_ms,dropped_ms;};
}
