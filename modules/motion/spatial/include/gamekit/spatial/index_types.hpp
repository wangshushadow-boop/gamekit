#pragma once
#include "gamekit/common/math.hpp"
#include <cstddef>
#include <cstdint>

namespace gamekit::spatial {
using math::Vec3;
using EntityId=std::uint64_t;
using LayerMask=std::uint32_t;

template<class Layer>
constexpr LayerMask layer(Layer value) noexcept {
    const auto index=static_cast<unsigned>(value);
    return index<32?LayerMask{1}<<index:0;
}

struct DefaultLayers {
    enum class Layer {objects};
    static constexpr std::size_t count=1;
    static constexpr LayerMask default_mask=layer(Layer::objects);
};

struct Config {
    double width_m{};
    bool indexed{true};
};

struct Cell {
    std::int64_t x,y,z;
    bool operator==(const Cell&)const noexcept=default;
};

// 查询返回值副本。position 保留宿主坐标，cell 仅用于观察分格结果。
template<class Layer,class Data>
struct SpatialEntry {
    EntityId id;
    Layer layer;
    Vec3 position;
    Cell cell;
    [[no_unique_address]] Data payload;
};
}
