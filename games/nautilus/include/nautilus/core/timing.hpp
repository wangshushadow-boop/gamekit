#pragma once
#include <cstdint>
namespace nautilus {
inline constexpr uint32_t simulation_hz=50,catch_up_steps=10;
static_assert(1000%simulation_hz==0);
inline constexpr uint32_t simulation_step_ms=1000/simulation_hz;
inline constexpr double motion_step_s=1./simulation_hz;
}
