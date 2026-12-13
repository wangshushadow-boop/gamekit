#include "ground.hpp"
#include <cmath>
#include <iostream>
#include <numbers>

using namespace gamekit::navigation;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

namespace {
// 半径 20 米的球面。经度从 +Y 转向 +X，纬度朝 +Z 增大。
Point surface(int lon, int lat, float r = 20) {
    constexpr auto rad = std::numbers::pi_v<float> / 180;
    return {r * std::sin(lon*rad) * std::cos(lat*rad),
            r * std::cos(lon*rad) * std::cos(lat*rad), r * std::sin(lat*rad)};
}

LocalFrame frame(int lon) {
    return {surface(lon,0), surface(lon,0,1), surface(lon+90,0,1)};
}

void strip(test::Ground& ground, int center, int low, int high, std::uint8_t area = 0) {
    for (int x = center-18; x < center+18; x += 3) {
        for (int z = low; z < high; z += 3) {
            const auto i = static_cast<std::uint32_t>(ground.vertices.size());
            ground.vertices.insert(ground.vertices.end(), {surface(x,z), surface(x,z+3),
                                   surface(x+3,z+3), surface(x+3,z)});
            ground.triangles.push_back({{i, i+1, i+2}, area});
            ground.triangles.push_back({{i, i+2, i+3}, area});
        }
    }
}
}

int main() {
    ChunkWorld chunks;
    test::Ground left, middle, right;
    strip(left, 54, -18, 18);
    strip(middle, 90, -18, -3);
    strip(middle, 90, 3, 18, 1);
    strip(right, 126, -18, 18);
    const ChunkPoint a{1,surface(45,0)}, b{3,surface(135,9)};
    const Portal south{1,2,surface(72,-9)}, north{1,2,surface(72,9)}, exit{2,3,surface(108,9)};
    CHECK(chunks.find_path(a,b).error == Error::no_mesh);
    CHECK(chunks.rebuild(1, frame(54), left.geometry()) == Error::none);
    CHECK(chunks.rebuild(2, frame(90), middle.geometry()) == Error::none);
    CHECK(chunks.connect(exit) == Error::no_mesh);
    CHECK(chunks.rebuild(3, frame(126), right.geometry()) == Error::none);
    CHECK(chunks.connect({1,1,a.point}) == Error::invalid_argument);
    CHECK(chunks.connect({1,2,{}}) == Error::no_polygon);
    CHECK(chunks.connect({1,2,north.point,-1}) == Error::invalid_argument);
    CHECK(chunks.connect(south) == Error::none);
    CHECK(chunks.connect(exit) == Error::none);
    const auto blocked = chunks.find_path(a,b);
    CHECK(blocked && !blocked.value.complete && chunks.is_current(blocked.value));
    CHECK(blocked.value.segments.back().chunk == 2);
    CHECK(blocked.value.segments.back().path.points.back().z < 0);

    // 先到达中间块的南侧孤岛。另一入口仍须展开，禁止把部分路径当作已到达出口。
    CHECK(chunks.connect(north) == Error::none);
    CHECK(chunks.connect({2,1,north.point}) == Error::invalid_argument);
    const auto route = chunks.find_path(a,b);
    CHECK(route && route.value.complete && route.value.segments.size() == 3);
    const auto& center = route.value.segments[1];
    CHECK(center.chunk == 2 && center.path.complete && center.path.points.front().z > 0);
    CHECK(center.path.points.front().y > 4 && center.path.points.back().y < -4);
    CHECK(chunks.find_path(b,a).value.complete);
    const auto detour = chunks.find_path({2,surface(90,-9)}, {2,surface(90,9)});
    CHECK(detour && detour.value.complete && detour.value.segments.size() == 3);
    CHECK(detour.value.segments[1].chunk == 1 && chunks.is_current(detour.value));
    Query only_south;
    only_south.allowed_areas = 1;
    only_south.half_extent = {50,50,50};
    const auto filtered = chunks.find_path(a,b,only_south);
    CHECK(filtered && !filtered.value.complete);
    CHECK(chunks.find_path(a,{3,{}}).error == Error::no_polygon);

    const auto local = chunks.find_path(a,{1,surface(51,6)});
    CHECK(local && local.value.complete && local.value.segments.size() == 1);
    CHECK(chunks.rebuild(2, {{}, {1,0,0}, {2,0,0}}, middle.geometry()) == Error::invalid_argument);
    CHECK(chunks.rebuild(2, frame(90), {}) == Error::invalid_argument);
    CHECK(chunks.is_current(route.value) && chunks.find_path(a,b).value.complete);

    test::Ground eroded;
    strip(eroded,90,-18,-3);
    CHECK(chunks.rebuild(2, frame(90), eroded.geometry()) == Error::none);
    CHECK(!chunks.is_current(route.value) && !chunks.is_current(blocked.value));
    CHECK(!chunks.is_current(detour.value));
    CHECK(chunks.is_current(local.value));
    CHECK(chunks.connect(north) == Error::no_polygon);
    CHECK(chunks.connect(south) == Error::none);
    const auto broken = chunks.find_path(a,b);
    CHECK(broken && !broken.value.complete && chunks.is_current(broken.value));
    CHECK(chunks.remove(2) && !chunks.remove(2) && !chunks.is_current(broken.value));
    CHECK(chunks.is_current(local.value));
    CHECK(chunks.rebuild(2, frame(90), middle.geometry()) == Error::none);
    CHECK(!chunks.find_path(a,b).value.complete && !chunks.is_current(route.value));
}
