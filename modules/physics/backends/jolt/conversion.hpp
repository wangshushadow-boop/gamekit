#pragma once

#include "gamekit/physics/types.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/Math/Quat.h>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace gamekit::physics::jolt {
inline void require(bool ok) {
    if (!ok) throw std::invalid_argument("invalid physics input");
}

inline bool finite(double x) {
    return std::isfinite(x) && std::abs(x) <= std::numeric_limits<float>::max();
}
inline bool positive(double x) { return finite(x) && float(x) > 0; }
inline bool finite(Vector v) { return finite(v.x) && finite(v.y) && finite(v.z); }
inline bool unit(Vector v) {
    return finite(v) && std::abs(v.x*v.x + v.y*v.y + v.z*v.z - 1) < 1.e-4;
}

inline JPH::Vec3 vec(Vector v) { return {float(v.x), float(v.y), float(v.z)}; }
template<class V> Vector vector(const V& v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline JPH::Quat rotation(Vector up) {
    return JPH::Quat::sFromTo(JPH::Vec3::sAxisY(), vec(up).Normalized());
}
}
