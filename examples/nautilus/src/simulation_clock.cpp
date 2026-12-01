#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
namespace nautilus {
uint32_t SimulationClock::accumulate(double elapsed_ms) noexcept {
    if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return 0;
    accumulator_=std::min(accumulator_+elapsed_ms,200.);
    const auto steps=static_cast<uint32_t>(accumulator_/20.);
    accumulator_-=steps*20.;
    return steps;
}
}
