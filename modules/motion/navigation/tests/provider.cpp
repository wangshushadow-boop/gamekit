#include "gamekit/navigation/navigation.hpp"
#include <stdexcept>

namespace gamekit::navigation {
namespace {
// 验证宿主工厂、查询预算和网格版本契约。此目标不链接 Recast。
struct Plane final : Mesh {};
bool return_empty_path = false;

class PlaneWorld final : public World {
    Error validate_config(const WorldConfig& config) const override {
        return config.max_nodes ? Error::none : Error::invalid_argument;
    }
    Error bind(const Mesh& candidate, const WorldConfig& config) override {
        // 模拟校验成功，但新工作区分配失败。
        if (config.max_nodes > 4096) return Error::out_of_memory;
        return dynamic_cast<const Plane*>(&candidate) ? Error::none : Error::incompatible_mesh;
    }
    Result<MeshPtr> bake(Geometry, const BuildConfig&) const override {
        return {Error::none, std::make_shared<Plane>()};
    }
    Result<Point> nearest_point(Point p, const Query&) const override {
        if (!mesh()) return {Error::no_mesh};
        return {Error::none, {p.x, 0, p.z}};
    }
    Result<bool> reachable(Point, Point, const Query&) const override {
        return mesh() ? Result<bool>{Error::none, true} : Result<bool>{Error::no_mesh};
    }
    Result<Path> find_path(Point a, Point b, const Query& query) const override {
        if (!mesh()) return {Error::no_mesh};
        if (return_empty_path) return {Error::none, {{}, true, revision()}};
        return {Error::none, {{nearest_point(a, query).value, nearest_point(b, query).value}, true, revision()}};
    }
};
}

std::unique_ptr<World> make_world(const WorldConfig& config) {
    auto world = std::make_unique<PlaneWorld>();
    if (world->apply_config(config) != Error::none) throw std::invalid_argument("invalid node budget");
    return world;
}
}

int main() {
    using namespace gamekit::navigation;
    auto a = make_world(), b = make_world();
    if (a->apply_config({32}) != Error::none || a->config().max_nodes != 32) return 9;
    if (a->revision() || a->is_current({}) || a->find_path({}, {}).error != Error::no_mesh) return 5;
    if (a->rebuild({}) != Error::none || b->load(a->mesh()) != Error::none) return 1;
    const auto path = a->find_path({0,1,0}, {1,1,2});
    if (!path || !a->is_current(path.value) || b->is_current(path.value)) return 2;
    if (a->load({}) != Error::invalid_argument || !a->is_current(path.value)) return 3;
    // 后端拒绝新网格后，原网格、路径和另一个世界都必须保持有效。
    struct ForeignMesh final : Mesh {};
    const auto shared = a->mesh();
    if (a->validate_config({8192}) != Error::none || a->apply_config({8192}) != Error::out_of_memory ||
        a->config().max_nodes != 32 || !a->is_current(path.value) || a->mesh() != shared) return 10;
    if (a->apply_config({64}) != Error::none || a->config().max_nodes != 64 ||
        b->config().max_nodes != 4096 || !a->is_current(path.value)) return 11;
    const auto other = b->find_path({0,1,0}, {1,1,2});
    if (!other || a->load(std::make_shared<ForeignMesh>()) != Error::incompatible_mesh) return 6;
    if (a->mesh() != shared || !a->is_current(path.value) || !a->reachable({}, {}).value) return 7;
    if (a->load(b->mesh()) != Error::none || a->is_current(path.value)) return 4;
    if (b->mesh() != shared || !b->is_current(other.value)) return 8;

    ChunkWorld chunks;
    const LocalFrame wall{{2,0,0}, {1,0,0}, {0,1,0}};
    if (chunks.rebuild(1, wall, {}) != Error::none || chunks.rebuild(2, {}, {}) != Error::none ||
        chunks.connect({1,2,{2,0,0}}) != Error::none) return 12;
    const auto route = chunks.find_path({1,{3,4,0}}, {2,{5,1,0}});
    if (!route || !route.value.complete || !chunks.is_current(route.value) ||
        route.value.segments.front().path.points.front().x != 2) return 13;
    // 模拟后端误报成功，检查目标块与接缝两种寻路都不会读取空数组。
    return_empty_path = true;
    if (chunks.find_path({1,{}}, {1,{}}).error != Error::query_failed ||
        chunks.find_path({1,{}}, {2,{}}).error != Error::query_failed) return 14;
}
