#pragma once

#include "recipe.hpp"

namespace gamekit::production {
// 已冻结批量和速度，入队后不再读取原配方。
struct ProductionPlan {
    std::string recipe_id;
    std::vector<Ingredient> inputs, outputs;
    Milliseconds duration_ms = 0;
    bool valid() const noexcept;
    bool operator==(const ProductionPlan&) const = default;
};

[[nodiscard]] Result<ProductionPlan> make_plan(const Recipe& recipe, std::uint32_t quantity = 1, double speed = 1);
}
