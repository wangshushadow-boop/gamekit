#include "gamekit/terrain/terrain.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace gamekit::terrain {
namespace {

bool contains(const TerrainSnapshot& grid, Rect area) noexcept {
    return !grid.heights.empty() && area.width && area.height &&
           area.x < grid.columns && area.width <= grid.columns - area.x &&
           area.y < grid.rows && area.height <= grid.rows - area.y;
}

std::size_t index(const TerrainSnapshot& grid, Point point) noexcept {
    return std::size_t{point.y} * grid.columns + point.x;
}

using Cavities = std::vector<Cavity>;

const Cavities& layers_at(const std::map<Point, Cavities>& cavities, Point point) noexcept {
    static const Cavities empty;
    const auto it = cavities.find(point);
    return it == cavities.end() ? empty : it->second;
}

bool valid_surface(std::int64_t height, const Cavities& cavities) noexcept {
    return std::in_range<std::int32_t>(height) &&
           (cavities.empty() || height > cavities.back().ceiling);
}

void excavate(Cavities& cavities, Cavity cut) {
    // 相交或相接的净空合为一层，避免产生厚度为零的支撑面。
    auto first = cavities.begin();
    while (first != cavities.end() && first->ceiling < cut.floor) ++first;
    auto last = first;
    while (last != cavities.end() && last->floor <= cut.ceiling) {
        cut.floor = std::min(cut.floor, last->floor);
        cut.ceiling = std::max(cut.ceiling, last->ceiling);
        ++last;
    }
    cavities.insert(cavities.erase(first, last), cut);
}

Cavities intersect(const Cavities& a, const Cavities& b) {
    Cavities shared;
    auto left = a.begin();
    auto right = b.begin();
    while (left != a.end() && right != b.end()) {
        const auto floor = std::max(left->floor, right->floor);
        const auto ceiling = std::min(left->ceiling, right->ceiling);
        if (floor < ceiling) shared.push_back({floor, ceiling});
        if (left->ceiling < right->ceiling) ++left;
        else ++right;
    }
    return shared;
}

void include(ChunkChanges& changes, std::uint32_t size, Point point) {
    const Point chunk{point.x / size, point.y / size};
    auto& bounds = changes.try_emplace(chunk, Rect{point.x, point.y, 1, 1}).first->second;
    const auto end_x = std::max(bounds.x + bounds.width, point.x + 1);
    const auto end_y = std::max(bounds.y + bounds.height, point.y + 1);
    bounds.x = std::min(bounds.x, point.x);
    bounds.y = std::min(bounds.y, point.y);
    bounds.width = end_x - bounds.x;
    bounds.height = end_y - bounds.y;
}

} // namespace

bool Terrain::validate_config(const TerrainConfig& config) const noexcept {
    return config.chunk_size > 0;
}

bool Terrain::apply_config(TerrainConfig config) noexcept {
    if (!validate_config(config)) return false;
    state_.config = config;
    return true;
}

std::optional<double> Terrain::sample(double x, double y) const noexcept {
    if (state_.heights.empty() || !(x >= 0 && x <= state_.columns - 1 && y >= 0 && y <= state_.rows - 1))
        return std::nullopt;

    // 边缘复用末行或末列，单行、单列也可直接插值。
    const auto left = static_cast<std::uint32_t>(x);
    const auto top = static_cast<std::uint32_t>(y);
    const auto right = std::min(left + 1, state_.columns - 1);
    const auto bottom = std::min(top + 1, state_.rows - 1);
    const auto interpolate_row = [&](std::size_t row) {
        const auto offset = row * state_.columns;
        return std::lerp(state_.heights[offset + left], state_.heights[offset + right], x - left);
    };
    return std::lerp(interpolate_row(top), interpolate_row(bottom), y - top);
}

std::optional<LayerSample> Terrain::sample_layers(double x, double y) const {
    const auto surface = sample(x, y);
    if (!surface) return std::nullopt;

    // 仅取插值权重非零的角点的公共净空，不跨实心墙延伸隧道。
    const Point start{static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y)};
    LayerSample result{*surface, layers_at(state_.cavities, start)};
    for (auto row = start.y; row <= std::ceil(y) && !result.cavities.empty(); ++row) {
        for (auto col = start.x; col <= std::ceil(x); ++col) {
            if (col != start.x || row != start.y)
                result.cavities = intersect(result.cavities, layers_at(state_.cavities, {col, row}));
        }
    }
    return result;
}

std::optional<Rect> Terrain::chunk_bounds(Point chunk) const noexcept {
    const auto size = state_.config.chunk_size;
    const auto x = std::uint64_t{chunk.x} * size;
    const auto y = std::uint64_t{chunk.y} * size;
    if (x >= state_.columns || y >= state_.rows) return std::nullopt;
    const auto left = static_cast<std::uint32_t>(x);
    const auto top = static_cast<std::uint32_t>(y);
    return Rect{left, top, std::min(size, state_.columns - left), std::min(size, state_.rows - top)};
}

bool Terrain::adjust(Rect area, std::int32_t delta) noexcept {
    if (!contains(state_, area) || delta == 0) return false;

    // 先检查整个矩形，不能溢出或挖穿已有隧道的顶板。
    for (auto y = area.y; y < area.y + area.height; ++y) {
        for (auto x = area.x; x < area.x + area.width; ++x) {
            const std::int64_t height = state_.heights[index(state_, {x, y})];
            if (!valid_surface(height + delta, layers_at(state_.cavities, {x, y}))) return false;
        }
    }
    for (auto y = area.y; y < area.y + area.height; ++y) {
        const auto offset = index(state_, {area.x, y});
        for (std::size_t i = offset; i < offset + area.width; ++i)
            state_.heights[i] += delta;
    }
    return true;
}

std::optional<ChunkChanges> Terrain::apply(std::span<const Edit> edits) {
    if (edits.empty()) return std::nullopt;
    // 只暂存本批涉及的点，后续命令优先读取前面命令的结果。
    std::map<Point, std::int32_t> heights;
    std::map<Point, Cavities> cavities;
    for (const auto& [area, operation] : edits) {
        if (!contains(state_, area)) return std::nullopt;
        const auto* delta = std::get_if<std::int32_t>(&operation);
        const auto* cut = std::get_if<Cavity>(&operation);
        if ((delta && *delta == 0) || (cut && cut->floor >= cut->ceiling)) return std::nullopt;
        for (auto y = area.y; y < area.y + area.height; ++y) {
            for (auto x = area.x; x < area.x + area.width; ++x) {
                const Point p{x, y};
                auto& height = heights.try_emplace(p, state_.heights[index(state_, p)]).first->second;
                if (delta) {
                    const std::int64_t next = std::int64_t{height} + *delta;
                    const auto it = cavities.find(p);
                    const auto& layers = it == cavities.end() ? layers_at(state_.cavities, p) : it->second;
                    if (!valid_surface(next, layers)) return std::nullopt;
                    height = static_cast<std::int32_t>(next);
                } else {
                    if (cut->ceiling >= height) return std::nullopt;
                    auto& layers = cavities.try_emplace(p, layers_at(state_.cavities, p)).first->second;
                    excavate(layers, *cut);
                }
            }
        }
    }

    ChunkChanges changes;
    for (const auto& [p, height] : heights) {
        const auto it = cavities.find(p);
        if (height != state_.heights[index(state_, p)] ||
            (it != cavities.end() && it->second != layers_at(state_.cavities, p)))
            include(changes, state_.config.chunk_size, p);
    }
    // 所有校验及分配均已完成，转移新增节点，再覆盖原有净空。
    for (const auto& [p, height] : heights) state_.heights[index(state_, p)] = height;
    state_.cavities.merge(cavities);
    for (auto& [p, layers] : cavities) state_.cavities.at(p) = std::move(layers);
    return changes;
}

bool Terrain::restore(TerrainSnapshot snapshot) {
    if (!validate_config(snapshot.config) || (snapshot.columns == 0) != (snapshot.rows == 0) ||
        std::uint64_t{snapshot.columns} * snapshot.rows != snapshot.heights.size()) return false;
    for (const auto& [p, layers] : snapshot.cavities) {
        if (p.x >= snapshot.columns || p.y >= snapshot.rows || layers.empty() ||
            !valid_surface(snapshot.heights[index(snapshot, p)], layers)) return false;
        for (std::size_t i = 0; i < layers.size(); ++i) {
            if (layers[i].floor >= layers[i].ceiling ||
                (i > 0 && layers[i - 1].ceiling >= layers[i].floor)) return false;
        }
    }
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::terrain
