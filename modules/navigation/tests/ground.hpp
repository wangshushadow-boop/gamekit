#pragma once

#include "gamekit/navigation/navigation.hpp"
#include <vector>

namespace gamekit::navigation::test {
// 在 XZ 平面拼接地面，公共边由体素化步骤合并。
struct Ground {
    std::vector<Point> vertices;
    std::vector<Triangle> triangles;

    void rectangle(float left, float bottom, float right, float top, std::uint8_t area = 0) {
        const auto i = static_cast<std::uint32_t>(vertices.size());
        vertices.insert(vertices.end(), {{left,0,bottom}, {left,0,top}, {right,0,top}, {right,0,bottom}});
        triangles.push_back({{i, i+1, i+2}, area});
        triangles.push_back({{i, i+2, i+3}, area});
    }

    Geometry geometry() const { return {vertices, triangles}; }
};
}
