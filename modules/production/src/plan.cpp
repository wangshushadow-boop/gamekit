#include "gamekit/production/plan.hpp"
#include <cmath>
#include <limits>
#include <utility>

namespace gamekit::production {
namespace {
bool valid_items(const std::vector<Ingredient>& items) noexcept {
    if (items.empty()) return false;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].item.empty() || !items[i].quantity) return false;
        for (std::size_t j = 0; j < i; ++j)
            if (items[i].item == items[j].item) return false;
    }
    return true;
}
}

bool Recipe::valid() const noexcept {
    return !id.empty() && valid_items(inputs) && valid_items(outputs);
}
bool ProductionPlan::valid() const noexcept {
    return !recipe_id.empty() && valid_items(inputs) && valid_items(outputs);
}

Result<ProductionPlan> make_plan(const Recipe& recipe, std::uint32_t quantity, double speed) {
    if (!recipe.valid() || !quantity || !std::isfinite(speed) || speed <= 0) return {Error::invalid_argument};
    ProductionPlan plan{recipe.id, recipe.inputs, recipe.outputs, recipe.duration_ms};
    for (auto* rows : {&plan.inputs, &plan.outputs}) {
        for (auto& row : *rows) {
            if (row.quantity > std::numeric_limits<std::uint32_t>::max() / quantity) return {Error::overflow};
            row.quantity *= quantity;
        }
    }
    if (recipe.duration_ms) {
        if (recipe.duration_ms > std::numeric_limits<Milliseconds>::max() / quantity) return {Error::overflow};
        plan.duration_ms = recipe.duration_ms * quantity;
        if (speed != 1) {
            const auto duration = std::ceil(static_cast<double>(plan.duration_ms) / speed);
            if (duration >= 0x1p64L) return {Error::overflow};
            plan.duration_ms = static_cast<Milliseconds>(duration);
        }
    }
    return {Error::none, std::move(plan)};
}
}
