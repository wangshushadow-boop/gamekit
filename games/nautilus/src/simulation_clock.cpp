#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
uint32_t SimulationClock::accumulate(double elapsed_ms) noexcept {
    if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return 0;
    const auto total=accumulator_+elapsed_ms;
    dropped_=std::max(0.,total-200.);
    accumulator_=std::min(total,200.);
    const auto steps=static_cast<uint32_t>(accumulator_/20.);
    accumulator_-=steps*20.;
    return steps;
}
}
