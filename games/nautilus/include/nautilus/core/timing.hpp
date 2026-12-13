#pragma once
#include <cstdint>
namespace nautilus {
// 宿主和实例的步长一致，分别累计余量。追帧上限用于同步更新，联机每轮至多提交一步。
inline constexpr uint32_t simulation_hz=50;
inline constexpr uint32_t catch_up_steps=10;
static_assert(1000%simulation_hz==0);
inline constexpr uint32_t simulation_step_ms=1000/simulation_hz;
inline constexpr double motion_step_s=1./simulation_hz;
}
