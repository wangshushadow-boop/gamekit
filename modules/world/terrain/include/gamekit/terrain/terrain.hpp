#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace gamekit::terrain {

struct Rect {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct TerrainSnapshot {
    std::uint32_t columns = 0;
    std::uint32_t rows = 0;
    std::vector<std::int32_t> heights;
    bool operator==(const TerrainSnapshot&) const = default;
};

class Terrain {
public:
    [[nodiscard]] std::optional<double> sample(double x, double y) const noexcept;
    [[nodiscard]] bool adjust(Rect area, std::int32_t delta) noexcept;

    [[nodiscard]] TerrainSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(TerrainSnapshot snapshot);

private:
    TerrainSnapshot state_;
};

} // namespace gamekit::terrain
