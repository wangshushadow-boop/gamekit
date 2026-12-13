#pragma once

#include <cstdint>
#include <optional>

namespace gamekit::needs {

struct Bounds {
    std::int32_t minimum;
    std::int32_t maximum;
};

// 每个模拟步消耗为负，恢复为正。结果限制在闭区间内，非法输入返回空。
[[nodiscard]] std::optional<std::int32_t> advance(
    std::int32_t value, Bounds bounds, std::int32_t change_per_tick, std::int32_t elapsed_ticks) noexcept;

} // namespace gamekit::needs
