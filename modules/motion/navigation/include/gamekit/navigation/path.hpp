#pragma once

#include "types.hpp"
#include <vector>

namespace gamekit::navigation {
struct Path {
    std::vector<Point> points;
    bool complete = false;
    std::uint64_t revision = 0;
};
}
