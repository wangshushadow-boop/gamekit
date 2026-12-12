#pragma once

namespace gamekit::physics {
// 只供创建它的世界在碰撞体结构未改变时恢复。
struct Snapshot {
    virtual ~Snapshot() = default;
};
}
