#pragma once
#include "index_types.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <variant>

namespace gamekit::spatial {
// 包围盒始终使用索引空间中的米制坐标，包含两端。
struct Bounds {
    Vec3 low,high;
    bool contains(Vec3 p)const noexcept {
        return low.x<=p.x&&p.x<=high.x&&low.y<=p.y&&p.y<=high.y&&low.z<=p.z&&p.z<=high.z;
    }
};

struct CartesianSpace {
    Vec3 meters(Vec3 p)const {
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))
            throw std::invalid_argument("空间坐标必须有限");
        return p;
    }
    double distance(Vec3 a,Vec3 b)const noexcept {
        const auto d=math::sub(a,b);
        return std::hypot(d.x,d.y,d.z);
    }
    double extent(double range)const noexcept {return range;}
};

class SphericalSpace {
public:
    explicit SphericalSpace(double radius_m):radius_(radius_m){
        if(!std::isfinite(radius_)||radius_<=0)throw std::invalid_argument("球面半径必须为有限正数");
    }
    Vec3 meters(Vec3 direction)const {
        if(!math::valid_unit(direction))throw std::invalid_argument("球面位置必须为单位方向");
        return math::surface_meters(direction,radius_);
    }
    double distance(Vec3 a,Vec3 b)const noexcept {
        return math::angular(a,b)*radius_;
    }
    double extent(double range)const noexcept {
        // 弦长不超过弧长和直径。预留归一化误差，精筛仍按真实弧长判断。
        return std::min(range,2*radius_)+8*std::numeric_limits<double>::epsilon()*radius_;
    }
private:
    double radius_;
};

using Space=std::variant<CartesianSpace,SphericalSpace>;

inline Bounds range_bounds(const auto& geometry,Vec3 center,double range){
    if(!std::isfinite(range)||range<0)throw std::invalid_argument("查询距离必须有限且非负");
    const auto p=geometry.meters(center);
    const auto r=geometry.extent(range);
    return {{p.x-r,p.y-r,p.z-r},{p.x+r,p.y+r,p.z+r}};
}
}
