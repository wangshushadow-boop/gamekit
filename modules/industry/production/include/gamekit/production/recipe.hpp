#pragma once

#include "types.hpp"
#include <string>
#include <vector>

namespace gamekit::production {
struct Ingredient {
    std::string item;
    std::uint32_t quantity = 0;
    bool operator==(const Ingredient&) const = default;
};

struct Recipe {
    std::string id;
    std::vector<Ingredient> inputs, outputs;
    Milliseconds duration_ms = 0; // 0 表示即时制作
    bool valid() const noexcept;
};
}
