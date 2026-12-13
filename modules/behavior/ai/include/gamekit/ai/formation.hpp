#pragma once

#include "types.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <span>

namespace gamekit::ai {
[[nodiscard]] inline Error calculate_formation(const FormationInput& input, std::span<Vec3> out) noexcept {
    if (!input.columns || !std::isfinite(input.spacing_m) || input.spacing_m < 0 || out.size() < input.count)
        return AI_INVALID_ARGUMENT;
    if (!input.count) return AI_OK;

    // 写入前检查最大横向和纵向偏移。最后一排按实际人数居中。
    const double half_width = (std::min(input.columns, input.count) - 1) * .5;
    const double last_row = (input.count - 1) / input.columns;
    if (std::max(half_width, last_row) * input.spacing_m > std::numeric_limits<float>::max())
        return AI_INVALID_ARGUMENT;
    for (std::uint32_t i = 0; i < input.count; ++i) {
        const auto row = i / input.columns;
        const auto column = i % input.columns;
        const auto used = std::min(input.columns, input.count - row * input.columns);
        out[i] = {static_cast<float>((column - (used - 1) * .5) * input.spacing_m), 0,
                  static_cast<float>(-double(row) * input.spacing_m)};
    }
    return AI_OK;
}
}
