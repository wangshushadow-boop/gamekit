#pragma once
#include "gamekit/spatial/cell_grid.hpp"
#include "nautilus/geometry.hpp"
#include "nautilus/entity_types.hpp"

namespace nautilus {
enum class Layer:uint8_t {actor,resource,bush,building,projectile,drop,scenery,nest,count};
using gamekit::spatial::layer;
using gamekit::spatial::LayerMask;
using gamekit::spatial::Cell;
// 地物、出生锚点和可同步实体使用独立编号空间。
struct SceneLayers {
    using Layer=nautilus::Layer;
    static constexpr size_t count=static_cast<size_t>(Layer::count);
    static constexpr auto default_mask=layer(Layer::scenery)-1;
    static constexpr EntityId geometry=1ULL<<63,anchor=1ULL<<62;
    static constexpr bool accepts(EntityId id,Layer type) noexcept {
        const auto prefix=type==Layer::scenery?geometry:type==Layer::nest?anchor:0;
        return (id&~max_entity_id)==prefix;
    }
};
using CellGrid=gamekit::spatial::CellGrid<SceneLayers>;
using CellEntry=gamekit::spatial::CellEntry<Layer>;
}
