#pragma once

#include "types.hpp"
#include <array>
#include <span>

namespace gamekit::physics {
using Triangle = std::array<std::uint32_t, 3>;

// 顶点和索引只在创建碰撞体期间借用。
struct Mesh {
    std::span<const Vector> vertices;
    std::span<const Triangle> triangles;
};

struct Box {
    Vector center;
    Vector up;
    Vector half_extent;
};

struct Cylinder {
    Vector base;
    Vector up;
    double radius;
    double height;
};

struct Capsule {
    double radius;
    double height; // 包含两端半球的总高度
};
}
