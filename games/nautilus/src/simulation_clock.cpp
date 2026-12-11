#include "nautilus/core/simulation_clock.hpp"
#include "nautilus/actor/motion_controller.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
uint32_t SimulationClock::accumulate(double elapsed_ms) noexcept {
    if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return 0;
    const auto total=accumulator_+elapsed_ms;
    dropped_=std::max(0.,total-200.);
    accumulator_=std::min(total,200.);
    constexpr double step_ms=motion_step_s*1000.;
    const auto steps=static_cast<uint32_t>(accumulator_/step_ms);
    accumulator_-=steps*step_ms;
    return steps;
}
}
