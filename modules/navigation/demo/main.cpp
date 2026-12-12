#include "gamekit/navigation/navigation.hpp"
#include <iostream>

using namespace gamekit::navigation;

int main() {
    // 两个相连的矩形形成 L 形走廊，法线朝 +Y。
    const Point vertices[]{
        {0,0,0}, {0,0,4}, {12,0,4}, {12,0,0},
        {8,0,4}, {8,0,12}, {12,0,12}
    };
    const Triangle triangles[]{
        {{0,1,2}}, {{0,2,3}}, {{4,5,6}}, {{4,6,2}}
    };
    auto world = make_world();
    const auto mesh = world->bake({vertices, triangles});
    if (!mesh || world->load(mesh.value) != Error::none) return 1;

    const auto path = world->find_path({2,0,2}, {10,0,10});
    if (!path || !path.value.complete || path.value.points.size() < 3) return 1;
    for (const auto p : path.value.points)
        std::cout << p.x << ' ' << p.y << ' ' << p.z << '\n';
    return 0;
}
