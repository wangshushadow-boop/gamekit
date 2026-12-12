#pragma once
#include "gamekit/spatial/spatial_index.hpp"
#include "nautilus/geometry.hpp"
#include "nautilus/entity_types.hpp"
#include <tuple>

namespace nautilus {
enum class Layer:uint8_t {actor,resource,bush,building,projectile,drop,scenery,nest,count};
using gamekit::spatial::layer;
using gamekit::spatial::LayerMask;
using gamekit::spatial::Cell;
using gamekit::spatial::CartesianSpace;
using gamekit::spatial::SphericalSpace;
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
    // 角色和障碍物按宿主数组槽位稳定遍历，避免哈希顺序影响模拟。
    static bool less(const auto& a,const auto& b)noexcept {
        return std::tie(a.layer,a.payload,a.id)<std::tie(b.layer,b.payload,b.id);
    }
};
using SceneIndex=gamekit::spatial::SpatialIndex<SceneLayers,std::size_t>;
}
