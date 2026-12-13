#pragma once

#include "shape.hpp"

namespace gamekit::physics {
// 参与世界模拟的刚体角色以中心定位。
struct CharacterConfig {
    Vector center;
    Vector up;
    Capsule shape;
    double support_depth;
};

// 单次扫掠以脚底定位。宿主传入已经计入重力的速度。
struct CharacterMove {
    Vector foot;
    Vector up;
    Capsule shape;
    Vector velocity;
    double dt;
    bool walk_on_ground;
};

struct CharacterStep {
    Vector foot;
    bool grounded;
    bool hit_ceiling;
};

struct Support {
    BodyHandle body;
    Vector velocity; // 支撑体在接触点处的速度
};
}
