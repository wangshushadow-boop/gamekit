#pragma once
#include <cstdint>
namespace nautilus {
// 世界与每个活动场景各持有自己的固定步累积器。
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
