#include "gamekit/terrain/terrain.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace gamekit::terrain {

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

bool Terrain::adjust(Rect area, std::int32_t delta) noexcept {
    auto& [columns, rows, heights] = state_;
    if (heights.empty() || delta == 0 || area.width == 0 || area.height == 0 ||
        area.x >= columns || area.width > columns - area.x ||
        area.y >= rows || area.height > rows - area.y) return false;

    // 先检查整个矩形，避免后面的点溢出时前面的点已被修改。
    for (std::size_t y = area.y; y < area.y + area.height; ++y) {
        const auto offset = y * columns + area.x;
        for (std::size_t i = offset; i < offset + area.width; ++i)
            if (!std::in_range<std::int32_t>(std::int64_t{heights[i]} + delta)) return false;
    }
    for (std::size_t y = area.y; y < area.y + area.height; ++y) {
        const auto offset = y * columns + area.x;
        for (std::size_t i = offset; i < offset + area.width; ++i)
            heights[i] += delta;
    }
    return true;
}

bool Terrain::restore(TerrainSnapshot snapshot) {
    if ((snapshot.columns == 0) != (snapshot.rows == 0) ||
        std::uint64_t{snapshot.columns} * snapshot.rows != snapshot.heights.size()) return false;
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::terrain
