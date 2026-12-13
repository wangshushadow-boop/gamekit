#include "gamekit/needs/needs.hpp"

#include <algorithm>

namespace gamekit::needs {

std::optional<std::int32_t> advance(
    std::int32_t value, Bounds bounds, std::int32_t change_per_tick, std::int32_t elapsed_ticks) noexcept {
    if (value < bounds.minimum || value > bounds.maximum || elapsed_ticks < 0)
        return std::nullopt;

    // 先扩宽再相乘，大步推进只在最后截断到需求范围。
    const auto next = value + std::int64_t{change_per_tick} * elapsed_ticks;
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(next, bounds.minimum, bounds.maximum));
}

} // namespace gamekit::needs
