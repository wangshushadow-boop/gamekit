#include "gamekit/navigation/navigation.hpp"

namespace gamekit::navigation {
namespace {
// 只验证宿主工厂、网格切换和版本契约。此目标不链接 Recast。
struct Plane final : Mesh {};

class PlaneWorld final : public World {
    Error bind(const Mesh& candidate) override {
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
        return {Error::none, {{nearest_point(a, query).value, nearest_point(b, query).value}, true, revision()}};
    }
};
}

std::unique_ptr<World> make_world(const WorldConfig&) { return std::make_unique<PlaneWorld>(); }
}

int main() {
    using namespace gamekit::navigation;
    auto a = make_world(), b = make_world();
    if (a->rebuild({}) != Error::none || b->load(a->mesh()) != Error::none) return 1;
    const auto path = a->find_path({0,1,0}, {1,1,2});
    if (!path || !a->is_current(path.value) || b->is_current(path.value)) return 2;
    if (a->load({}) != Error::invalid_argument || !a->is_current(path.value)) return 3;
    if (a->load(b->mesh()) != Error::none || a->is_current(path.value)) return 4;
}
