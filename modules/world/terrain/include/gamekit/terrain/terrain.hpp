#pragma once

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace gamekit::terrain {

struct Point {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    auto operator<=>(const Point&) const = default;
};

struct Rect {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    bool operator==(const Rect&) const = default;
};

struct Cavity {
    std::int32_t floor = 0;
    std::int32_t ceiling = 0;
    bool operator==(const Cavity&) const = default;
};

struct LayerSample {
    double surface = 0;
    std::vector<Cavity> cavities;
};

struct Edit {
    Rect area;
    // 高程增量或要挖空的绝对高度区间。
    std::variant<std::int32_t, Cavity> operation;
};

// 键为块坐标，值为该块内实际变化的采样点包围矩形（全局网格坐标）。
using ChunkChanges = std::map<Point, Rect>;

struct TerrainConfig {
    std::uint32_t chunk_size = 32;
    bool operator==(const TerrainConfig&) const = default;
};

struct TerrainSnapshot {
    std::uint32_t columns = 0;
    std::uint32_t rows = 0;
    std::vector<std::int32_t> heights;
    TerrainConfig config{};
    std::map<Point, std::vector<Cavity>> cavities{};
    bool operator==(const TerrainSnapshot&) const = default;
};

class Terrain {
public:
    [[nodiscard]] TerrainConfig config() const noexcept { return state_.config; }
    [[nodiscard]] bool validate_config(const TerrainConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(TerrainConfig config) noexcept;

    [[nodiscard]] std::optional<double> sample(double x, double y) const noexcept;
    [[nodiscard]] std::optional<LayerSample> sample_layers(double x, double y) const;
    [[nodiscard]] std::optional<Rect> chunk_bounds(Point chunk) const noexcept;
    [[nodiscard]] bool adjust(Rect area, std::int32_t delta) noexcept;
    [[nodiscard]] std::optional<ChunkChanges> apply(std::span<const Edit> edits);

    [[nodiscard]] TerrainSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(TerrainSnapshot snapshot);

private:
    TerrainSnapshot state_;
};

} // namespace gamekit::terrain
