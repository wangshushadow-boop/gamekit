#pragma once

#include "mesh.hpp"
#include "path.hpp"
#include "query.hpp"
#include <atomic>
#include <utility>

namespace gamekit::navigation {
struct WorldConfig {
    std::uint32_t max_nodes = 4096;
};

// 同一世界由宿主串行驱动。只读网格可以共享，查询工作区不能共享。
class World {
public:
    virtual ~World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    [[nodiscard]] virtual Result<MeshPtr> bake(Geometry geometry, const BuildConfig& config = {}) const = 0;

    [[nodiscard]] Error load(MeshPtr mesh) {
        if (!mesh) return Error::invalid_argument;
        if (const auto e = bind(*mesh); e != Error::none) return e;
        mesh_ = std::move(mesh);
        revision_ = next_revision_.fetch_add(1, std::memory_order_relaxed);
        return Error::none;
    }

    [[nodiscard]] Error rebuild(Geometry geometry, const BuildConfig& config = {}) {
        auto result = bake(geometry, config);
        return result ? load(std::move(result.value)) : result.error;
    }

    MeshPtr mesh() const noexcept { return mesh_; }
    std::uint64_t revision() const noexcept { return revision_; }
    bool is_current(const Path& path) const noexcept {
        return revision_ != 0 && path.revision == revision_;
    }

    [[nodiscard]] virtual Result<Point> nearest_point(Point point, const Query& query = {}) const = 0;
    [[nodiscard]] virtual Result<Path> find_path(Point start, Point end, const Query& query = {}) const = 0;
    [[nodiscard]] virtual Result<bool> reachable(Point start, Point end, const Query& query = {}) const = 0;

protected:
    World() = default;

private:
    // 后端只在新查询工作区就绪后切换。失败时必须继续使用原网格。
    virtual Error bind(const Mesh& mesh) = 0;

    inline static std::atomic<std::uint64_t> next_revision_{1};
    MeshPtr mesh_;
    std::uint64_t revision_ = 0;
};

// 每个程序链接一个后端工厂。
std::unique_ptr<World> make_world(const WorldConfig& config = {});
}
