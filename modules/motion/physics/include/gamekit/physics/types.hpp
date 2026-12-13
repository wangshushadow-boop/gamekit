#pragma once

#include <cstdint>

namespace gamekit::physics {
struct Vector {
    double x = 0, y = 0, z = 0;
};

// 由世界签发。默认构造、跨世界和已删除对象的句柄均无效。
class BodyHandle {
public:
    BodyHandle() = default;
    bool operator==(const BodyHandle&) const = default;

private:
    friend class World;
    BodyHandle(std::uint64_t owner, std::uint32_t slot, std::uint64_t generation)
        : owner_(owner), generation_(generation), slot_(slot) {}

    std::uint64_t owner_ = 0;
    std::uint64_t generation_ = 0;
    std::uint32_t slot_ = 0;
};
}
