#pragma once

#include "types.hpp"
#include <array>

namespace gamekit::navigation {
struct Query {
    // 起终点分别在这个半尺寸的包围盒内投影到允许通行的多边形。
    Point half_extent{1, 2, 1};
    std::uint16_t allowed_areas = 0xffff;
    std::array<float, area_count> costs = [] {
        std::array<float, area_count> values{};
        values.fill(1);
        return values;
    }();
};
}
