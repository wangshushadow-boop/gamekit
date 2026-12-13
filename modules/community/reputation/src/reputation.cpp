#include "gamekit/reputation/reputation.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace gamekit::reputation {

Reputation::Reputation(Rules rules, Score initial) : rules_(std::move(rules)), score_(initial) {
    if (initial < rules_.minimum || initial > rules_.maximum)
        throw std::invalid_argument("invalid reputation range or initial score");
    Score previous = rules_.minimum;
    for (const auto threshold : rules_.thresholds) {
        if (threshold <= previous || threshold > rules_.maximum)
            throw std::invalid_argument("invalid reputation threshold");
        previous = threshold;
    }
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
