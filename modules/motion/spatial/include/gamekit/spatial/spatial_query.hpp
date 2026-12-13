#pragma once
#include "types.hpp"
#include <span>
namespace gamekit::spatial {
// 接口仅转发同步查询，不拥有物理世界，不实现几何算法。
struct SpatialQuery {
    gamekit_segment_query provider{};
    void* user{};
    bool blocked(const std::array<double,6>& segment,std::span<const double> spheres,
        double surface_radius_m,double clearance_m,bool escape) const noexcept {
        return !provider||provider(user,segment.data(),spheres.data(),static_cast<uint32_t>(spheres.size()/4),
            surface_radius_m,clearance_m,escape?1:0)!=0;
    }
};
}
