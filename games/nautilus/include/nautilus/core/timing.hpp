#pragma once
#include <cstdint>
namespace nautilus {
inline constexpr uint32_t simulation_hz=50,catch_up_steps=10;
inline constexpr double motion_step_s=1./simulation_hz;
}
