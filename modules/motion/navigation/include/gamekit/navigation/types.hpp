#pragma once

#include <cstdint>

namespace gamekit::navigation {
struct Point {
    float x = 0, y = 0, z = 0;
};

enum class Error {
    none,
    invalid_argument,
    no_mesh,
    incompatible_mesh,
    no_walkable_surface,
    no_polygon,
    build_failed,
    query_failed,
    search_limit,
    out_of_memory
};

template<class T>
struct Result {
    Error error = Error::none;
    T value{};
    explicit operator bool() const noexcept { return error == Error::none; }
};

inline constexpr unsigned area_count = 16;
}
