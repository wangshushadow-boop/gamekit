#pragma once

#include "world.hpp"
#include <map>

namespace gamekit::navigation {
using ChunkId = std::uint64_t;

struct LocalFrame {
    Point origin{};
    Point up{0, 1, 0};
    Point x_axis{1, 0, 0};
};

struct ChunkPoint {
    ChunkId chunk;
    Point point;
};

// 宿主保证两侧投影点之间可通行。容差覆盖网格收边，单位米。
struct Portal {
    ChunkId a, b;
    Point point;
    float tolerance_m = .8f;
};

struct ChunkSegment {
    ChunkId chunk;
    Path path;
};

struct ChunkPath {
    std::vector<ChunkSegment> segments;
    bool complete = false;
};

// 几何、接缝和路径点均为世界坐标，查询框沿各块局部轴。
class ChunkWorld {
public:
    [[nodiscard]] Error rebuild(ChunkId id, LocalFrame frame, Geometry geometry,
                                const BuildConfig& config = {});
    [[nodiscard]] bool remove(ChunkId id);
    [[nodiscard]] Error connect(Portal portal);
    [[nodiscard]] Result<ChunkPath> find_path(ChunkPoint start, ChunkPoint end,
                                               const Query& query = {}) const;
    [[nodiscard]] bool is_current(const ChunkPath& path) const noexcept;

private:
    struct Chunk {
        LocalFrame frame;
        Point z_axis;
        std::unique_ptr<World> world;

        Point local(Point point) const;
        Point global(Point point) const;
    };
    std::map<ChunkId, Chunk> chunks_;
    std::vector<Portal> portals_;
    void disconnect(ChunkId id);
};
}
