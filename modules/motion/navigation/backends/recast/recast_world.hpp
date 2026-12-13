#pragma once

#include "gamekit/navigation/world.hpp"
#include <DetourNavMesh.h>
#include <DetourNavMeshQuery.h>
#include <array>
#include <vector>

namespace gamekit::navigation::recast {
struct BakedMesh final : Mesh {
    dtNavMesh nav;
};

struct Location {
    dtPolyRef polygon = 0;
    std::array<float, 3> position{};
};

// Detour 会在查询过程中改写搜索节点和开放列表。
struct Workspace {
    dtNavMeshQuery query;
    std::vector<dtPolyRef> corridor;
    std::vector<float> corners;
};

struct Route {
    Location start, end;
    int count = 0;
    bool complete = false;
};

class RecastWorld final : public World {
public:
    Error validate_config(const WorldConfig& config) const override;
    Result<MeshPtr> bake(Geometry geometry, const BuildConfig& config) const override;
    Result<Point> nearest_point(Point point, const Query& query) const override;
    Result<Path> find_path(Point start, Point end, const Query& query) const override;
    Result<bool> reachable(Point start, Point end, const Query& query) const override;

private:
    Error bind(const Mesh& mesh, const WorldConfig& config) override;
    Result<Location> locate(Point point, Point extent, const dtQueryFilter& filter) const;
    Result<Route> search(Point start, Point end, const Query& query) const;

    std::unique_ptr<Workspace> workspace_;
};

Error query_error(dtStatus status) noexcept;
Error configure_filter(const Query& query, dtQueryFilter& filter) noexcept;
}
