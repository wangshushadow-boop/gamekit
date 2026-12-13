#include "gamekit/reputation/reputation.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace gamekit::reputation {

Reputation::Reputation(Rules rules, Score initial) : rules_(std::move(rules)), score_(initial) {
    if (!validate_config(rules_))
        throw std::invalid_argument("invalid reputation rules or initial score");
}

bool Reputation::validate_config(const Rules& rules) const noexcept {
    if (score_ < rules.minimum || score_ > rules.maximum) return false;
    Score previous = rules.minimum;
    for (const auto threshold : rules.thresholds) {
        if (threshold <= previous || threshold > rules.maximum) return false;
        previous = threshold;
    }
    return true;
}

bool Reputation::apply_config(Rules rules) noexcept {
    if (!validate_config(rules)) return false;
    rules_ = std::move(rules);
    return true;
}

std::size_t Reputation::level() const noexcept {
    const auto& levels = rules_.thresholds;
    const auto next = std::upper_bound(levels.begin(), levels.end(), score_);
    return static_cast<std::size_t>(next - levels.begin());
}

Change Reputation::adjust(Score delta) noexcept {
    const auto before = score_;
    const auto previous_level = level();
    // 先按整数表示范围防溢出，避免直接计算跨正负两端的分差或对最小负数取反。
    if (delta > 0 && score_ > std::numeric_limits<Score>::max() - delta)
        score_ = rules_.maximum;
    else if (delta < 0 && score_ < std::numeric_limits<Score>::min() - delta)
        score_ = rules_.minimum;
    else
        score_ = std::clamp(score_ + delta, rules_.minimum, rules_.maximum);
    return {before, score_, previous_level, level()};
}

bool Reputation::restore(const Snapshot& snapshot) noexcept {
    if (snapshot.rules != rules_ || snapshot.score < rules_.minimum || snapshot.score > rules_.maximum)
        return false;
    score_ = snapshot.score;
    return true;
}

} // namespace gamekit::reputation
