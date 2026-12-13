#include "recast_world.hpp"
#include <DetourNavMeshBuilder.h>
#include <DetourAlloc.h>
#include <Recast.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <new>
#include <utility>

namespace gamekit::navigation::recast {
namespace {
static_assert(area_count <= DT_MAX_AREAS && area_count <= RC_WALKABLE_AREA);

bool positive(float value) { return std::isfinite(value) && value > 0; }

bool valid(const BuildConfig& c) {
    return positive(c.cell_size_m) && positive(c.cell_height_m) &&
           std::isfinite(1.f / c.cell_size_m) && std::isfinite(1.f / c.cell_height_m) &&
           positive(c.agent_height_m) && std::isfinite(c.agent_radius_m) && c.agent_radius_m >= 0 &&
           std::isfinite(c.max_climb_m) && c.max_climb_m >= 0 &&
           c.max_climb_m < c.agent_height_m && c.max_slope_deg > 0 && c.max_slope_deg < 90;
}

bool valid_triangle(Point a, Point b, Point c) {
    const float ux = b.x-a.x, uy = b.y-a.y, uz = b.z-a.z;
    const float vx = c.x-a.x, vy = c.y-a.y, vz = c.z-a.z;
    const float x = uy*vz-uz*vy, y = uz*vx-ux*vz, z = ux*vy-uy*vx;
    return positive(x*x + y*y + z*z);
}

Error rasterize(rcContext& ctx, Geometry input, const BuildConfig& config,
                int height, int climb, rcCompactHeightfield& compact) {
    // Recast 接受紧密排列的标量数组，避免依赖公开类型的内存布局。
    constexpr auto limit = std::numeric_limits<int>::max() / 3;
    if (input.vertices.empty() || input.triangles.empty() ||
        input.vertices.size() > limit || input.triangles.size() > limit) return Error::invalid_argument;

    std::vector<float> vertices;
    vertices.reserve(input.vertices.size() * 3);
    for (const auto& p : input.vertices) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return Error::invalid_argument;
        vertices.insert(vertices.end(), {p.x, p.y, p.z});
    }
    std::vector<int> indices;
    std::vector<unsigned char> areas;
    indices.reserve(input.triangles.size() * 3);
    areas.reserve(input.triangles.size());
    for (const auto& triangle : input.triangles) {
        if (triangle.area >= area_count) return Error::invalid_argument;
        const auto& t = triangle.indices;
        for (auto index : t) {
            if (index >= input.vertices.size()) return Error::invalid_argument;
            indices.push_back(static_cast<int>(index));
        }
        if (!valid_triangle(input.vertices[t[0]], input.vertices[t[1]], input.vertices[t[2]]))
            return Error::invalid_argument;
        // Recast 将 0 留给不可通行面，烘焙完成后再转回宿主区域编号。
        areas.push_back(static_cast<unsigned char>(triangle.area + 1));
    }

    const auto nv = static_cast<int>(input.vertices.size());
    const auto nt = static_cast<int>(input.triangles.size());
    const float cs = config.cell_size_m, ch = config.cell_height_m;
    float low[3], high[3];
    rcCalcBounds(vertices.data(), nv, low, high);
    const float width = std::ceil((high[0] - low[0]) / cs);
    const float depth = std::ceil((high[2] - low[2]) / cs);
    // 单块网格限制体素预算，在转换为后端整数坐标前拦截溢出。
    if (!positive(width) || !positive(depth) || width > 4096 || depth > 4096 ||
        width * depth > 4194304 || (high[1] - low[1]) / ch > RC_SPAN_MAX_HEIGHT - 2)
        return Error::invalid_argument;
    high[1] += 2 * ch;
    if (!std::isfinite(high[1])) return Error::invalid_argument;

    rcHeightfield field;
    if (!rcCreateHeightfield(&ctx, field, int(width), int(depth), low, high, cs, ch))
        return Error::build_failed;
    rcClearUnwalkableTriangles(&ctx, config.max_slope_deg, vertices.data(), nv, indices.data(), nt, areas.data());
    if (!rcRasterizeTriangles(&ctx, vertices.data(), nv, indices.data(), areas.data(), nt, field, climb))
        return Error::build_failed;
    rcFilterLowHangingWalkableObstacles(&ctx, climb, field);
    rcFilterLedgeSpans(&ctx, height, climb, field);
    rcFilterWalkableLowHeightSpans(&ctx, height, field);
    if (!rcGetHeightFieldSpanCount(&ctx, field)) return Error::no_walkable_surface;
    if (!rcBuildCompactHeightfield(&ctx, height, climb, field, compact)) return Error::build_failed;
    return Error::none;
}

Result<MeshPtr> build(Geometry geometry, const BuildConfig& config) {
    if (!valid(config)) return {Error::invalid_argument};
    const auto height = std::ceil(config.agent_height_m / config.cell_height_m);
    const auto climb = std::floor(config.max_climb_m / config.cell_height_m);
    const auto radius = std::ceil(config.agent_radius_m / config.cell_size_m);
    if (height < 3 || height > 255 || radius > 127) return {Error::invalid_argument};

    rcContext ctx(false);
    rcCompactHeightfield field;
    if (const auto e = rasterize(ctx, geometry, config, int(height), int(climb), field); e != Error::none)
        return {e};
    if (radius > 0 && !rcErodeWalkableArea(&ctx, int(radius), field)) return {Error::build_failed};
    if (!rcBuildDistanceField(&ctx, field) || !rcBuildRegions(&ctx, field, 0, 0, 0))
        return {Error::build_failed};

    rcContourSet contours;
    if (!rcBuildContours(&ctx, field, 1.3f, 0, contours)) return {Error::build_failed};
    if (!contours.nconts) return {Error::no_walkable_surface};
    rcPolyMesh polygons;
    if (!rcBuildPolyMesh(&ctx, contours, DT_VERTS_PER_POLYGON, polygons)) return {Error::build_failed};
    if (!polygons.npolys) return {Error::no_walkable_surface};
    if (polygons.nverts >= 65535 || polygons.npolys >= 32768) return {Error::build_failed};
    // Recast 1.6 的细节网格需要显式释放内部数组，所有返回路径都由配套释放函数回收。
    std::unique_ptr<rcPolyMeshDetail, decltype(&rcFreePolyMeshDetail)> detail(
        rcAllocPolyMeshDetail(), rcFreePolyMeshDetail);
    if (!detail) return {Error::out_of_memory};
    if (!rcBuildPolyMeshDetail(&ctx, polygons, field, 6 * field.cs, field.ch, *detail))
        return {Error::build_failed};
    for (int i = 0; i < polygons.npolys; ++i) {
        auto& area = polygons.areas[i];
        if (!area || area > area_count) return {Error::build_failed};
        --area;
        polygons.flags[i] = static_cast<unsigned short>(1u << area);
    }

    dtNavMeshCreateParams params{};
    params.verts = polygons.verts;
    params.vertCount = polygons.nverts;
    params.polys = polygons.polys;
    params.polyAreas = polygons.areas;
    params.polyFlags = polygons.flags;
    params.polyCount = polygons.npolys;
    params.nvp = polygons.nvp;
    params.detailMeshes = detail->meshes;
    params.detailVerts = detail->verts;
    params.detailVertsCount = detail->nverts;
    params.detailTris = detail->tris;
    params.detailTriCount = detail->ntris;
    params.walkableHeight = config.agent_height_m;
    params.walkableRadius = config.agent_radius_m;
    params.walkableClimb = config.max_climb_m;
    std::copy_n(polygons.bmin, 3, params.bmin);
    std::copy_n(polygons.bmax, 3, params.bmax);
    params.cs = polygons.cs;
    params.ch = polygons.ch;
    params.buildBvTree = true;

    auto mesh = std::make_shared<BakedMesh>();
    unsigned char* data = nullptr;
    int size = 0;
    if (!dtCreateNavMeshData(&params, &data, &size)) return {Error::build_failed};
    // 初始化成功后缓冲区所有权移交 Detour。
    const auto status = mesh->nav.init(data, size, DT_TILE_FREE_DATA);
    if (dtStatusFailed(status)) {
        dtFree(data);
        return {dtStatusDetail(status, DT_OUT_OF_MEMORY) ? Error::out_of_memory : Error::build_failed};
    }
    return {Error::none, std::move(mesh)};
}
}

Result<MeshPtr> RecastWorld::bake(Geometry geometry, const BuildConfig& config) const {
    try {
        return build(geometry, config);
    } catch (const std::bad_alloc&) {
        return {Error::out_of_memory};
    }
}
}
