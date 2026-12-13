#pragma once
#include "types.h"
#include <array>
namespace gamekit::spatial {
// 世界坐标单位米，方向为单位向量。不包含任何引擎类型。
using Point=std::array<double,3>;
struct NavigationRequest {
    Point position,forward;
    double distance_m,clearance_m;
    bool avoid;
};
struct NavigationResult {
    Point position,forward;
    double travelled_m;
    bool blocked;
};
}
