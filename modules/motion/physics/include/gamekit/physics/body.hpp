#pragma once

#include "types.hpp"

namespace gamekit::physics {
enum class Motion { kinematic, dynamic };

struct Pose {
    Vector center;
    Vector up;
    Vector forward;
};

struct RigidBox {
    Pose pose;
    Vector half_extent;
    Motion motion;
    double mass_kg;
    double friction;
};

struct BodyState {
    Vector position;
    Vector velocity;
};
}
