#include "ground.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::navigation;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    const Point start{2,0,2}, end{16,0,2};
    auto world = make_world();
    CHECK(world->find_path(start, end).error == Error::no_mesh);
    CHECK(!world->mesh() && !world->is_current({}));
    try { make_world({0}); return 1; } catch (const std::invalid_argument&) {}

    test::Ground floor;
    floor.rectangle(0,0,6,6);
    floor.rectangle(6,0,12,6,1);
    floor.rectangle(12,0,18,6);
    CHECK(world->rebuild(floor.geometry()) == Error::none);
    const auto mesh = world->mesh();
    const auto path = world->find_path(start, end);
    CHECK(path && path.value.complete && world->is_current(path.value));
    CHECK(path.value.points.size() == 2 && std::abs(path.value.points.back().x - end.x) < .01f);
    const auto projected = world->nearest_point({2,1,2});
    CHECK(projected && std::abs(projected.value.y) < .2f);
    CHECK(world->nearest_point({-4,0,2}).error == Error::no_polygon);
    Query wide;
    wide.half_extent = {100, 2, 100};
    CHECK(world->nearest_point({-4,0,2}, wide));
    Query narrow;
    narrow.half_extent.y = .1f;
    CHECK(world->nearest_point({2,1,2}, narrow).error == Error::no_polygon);
    const auto same = world->find_path(start, start);
    CHECK(same && same.value.complete && !same.value.points.empty());

    // 禁用区域 1 后，两个端点仍在网格上，但中间的通路被切断。
    Query restricted;
    restricted.allowed_areas = 1;
    CHECK(world->nearest_point({9,0,2}, restricted).error == Error::no_polygon);
    const auto blocked = world->reachable(start, end, restricted);
    CHECK(blocked && !blocked.value);
    const auto partial = world->find_path(start, end, restricted);
    CHECK(partial && !partial.value.complete && !partial.value.points.empty());
    CHECK(partial.value.points.back().x < 7);
    CHECK(world->reachable(start, end).value);

    Query invalid;
    invalid.costs[0] = .5f;
    CHECK(world->find_path(start, end, invalid).error == Error::invalid_argument);
    invalid = {};
    invalid.half_extent.z = std::numeric_limits<float>::infinity();
    CHECK(world->nearest_point(start, invalid).error == Error::invalid_argument);
    CHECK(world->nearest_point({NAN,0,0}).error == Error::invalid_argument);

    // 加载或重建失败时，旧查询和已有路径都继续有效。
    struct ForeignMesh final : Mesh {};
    CHECK(world->load(std::make_shared<ForeignMesh>()) == Error::incompatible_mesh);
    CHECK(world->rebuild({}) == Error::invalid_argument);
    auto bad = floor;
    bad.triangles.back().indices[0] = 999;
    CHECK(world->rebuild(bad.geometry()) == Error::invalid_argument);
    CHECK(world->rebuild(floor.geometry(), {.cell_size_m=0}) == Error::invalid_argument);
    CHECK(world->mesh() == mesh && world->is_current(path.value));

    test::Ground inverted;
    inverted.rectangle(0,0,6,6);
    for (auto& triangle : inverted.triangles)
        std::swap(triangle.indices[1], triangle.indices[2]);
    CHECK(world->rebuild(inverted.geometry()) == Error::no_walkable_surface);
    CHECK(world->is_current(path.value) && world->reachable(start, end).value);

    auto other = make_world();
    CHECK(other->load(mesh) == Error::none && !other->is_current(path.value));
    // 加入上方绕行通道，提高直行代价后应选择较长的低成本路径。
    floor.rectangle(0,6,18,12);
    CHECK(world->rebuild(floor.geometry()) == Error::none && !world->is_current(path.value));
    CHECK(world->reachable(start, end, restricted).value);
    const auto unchanged = other->reachable(start, end, restricted);
    CHECK(unchanged && !unchanged.value);
    Query expensive;
    expensive.costs[1] = 20;
    const auto detour = world->find_path(start, end, expensive);
    CHECK(detour && detour.value.complete);
    CHECK(std::ranges::any_of(detour.value.points, [](Point p) { return p.z > 5; }));

    // 节点预算不足是查询错误，不能解释成不可达。
    test::Ground strips;
    for (unsigned i = 0; i < 10; ++i)
        strips.rectangle(4.f*i, 0, 4.f*i+4, 6, static_cast<std::uint8_t>(i%2));
    auto limited = make_world({4});
    CHECK(limited->rebuild(strips.geometry()) == Error::none);
    CHECK(limited->reachable(start, {38,0,2}).error == Error::search_limit);

    // 调整搜索预算只替换工作区，不重新烘焙或使已有路径失效。
    const auto strips_mesh = limited->mesh();
    auto budget = limited->config();
    budget.max_nodes = 128;
    CHECK(limited->validate_config(budget) == Error::none);
    CHECK(limited->config().max_nodes == 4);
    CHECK(limited->apply_config(budget) == Error::none);
    const auto full = limited->find_path(start, {38,0,2});
    CHECK(full && full.value.complete && limited->mesh() == strips_mesh);
    CHECK(limited->validate_config({3}) == Error::invalid_argument);
    CHECK(limited->apply_config({65536}) == Error::invalid_argument);
    CHECK(limited->config().max_nodes == 128 && limited->is_current(full.value));
    CHECK(limited->reachable(start, {38,0,2}).value);
    CHECK(limited->apply_config({4}) == Error::none);
    CHECK(limited->find_path(start, {38,0,2}).error == Error::search_limit);
    CHECK(limited->mesh() == strips_mesh && limited->is_current(full.value));
}
