#pragma once

#include "types.hpp"
#include <array>
#include <memory>
#include <span>

namespace gamekit::navigation {
struct Triangle {
    std::array<std::uint32_t, 3> indices;
    std::uint8_t area = 0;
};

// 只在烘焙期间借用。顶点使用米制坐标，三角形法线朝向可通行的一侧。
struct Geometry {
    std::span<const Point> vertices;
    std::span<const Triangle> triangles;
};

struct BuildConfig {
    float cell_size_m = .2f;
    float cell_height_m = .1f;
    float agent_height_m = 1.8f;
    float agent_radius_m = .3f;
    float max_climb_m = .4f;
    float max_slope_deg = 45;
};

// 不可变的烘焙结果可由多个场景共享，原始几何由宿主保管。
struct Mesh {
    virtual ~Mesh() = default;
};
using MeshPtr = std::shared_ptr<const Mesh>;
}
