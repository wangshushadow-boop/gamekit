#include "gamekit/interaction/interaction.hpp"
#include <cmath>

namespace gamekit::interaction {
namespace {
bool valid_cosine(double value) noexcept {
    return value >= -1 && value <= 1;
}

bool valid_length(double value) noexcept {
    return value >= 0 && std::isfinite(value);
}

double gap(const Candidate& candidate) noexcept {
    return candidate.distance - candidate.radius;
}
}

bool Query::valid() const noexcept {
    return valid_length(reach) && valid_cosine(min_facing_cos);
}

Error Query::check(const Candidate& candidate) const noexcept {
    if (!valid()) return Error::invalid_input;
    if (target && candidate.id != target) return Error::not_found;
    return evaluate(candidate);
}

Error Query::evaluate(const Candidate& candidate) const noexcept {
    if (!candidate.id || !valid_length(candidate.distance) || !valid_length(candidate.radius) ||
        !valid_cosine(candidate.facing_cos)) return Error::invalid_input;
    if (!candidate.available) return Error::unavailable;
    const double distance = gap(candidate);
    if (distance > reach || (!include_boundary && distance == reach)) return Error::out_of_reach;
    if (candidate.facing_cos < min_facing_cos) return Error::outside_cone;
    return Error::none;
}

bool Query::better(const Candidate& candidate, const Candidate& best) noexcept {
    if (candidate.priority != best.priority) return candidate.priority > best.priority;
    if (gap(candidate) != gap(best)) return gap(candidate) < gap(best);
    // 完全同分时保留先遇到的候选。
    return candidate.facing_cos > best.facing_cos;
}

} // namespace gamekit::interaction
