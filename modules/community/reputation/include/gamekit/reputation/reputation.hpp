#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gamekit::reputation {

using Score = std::int64_t;

struct Rules {
    Score minimum;
    Score maximum;
    // 第 0 级从下限开始，后续各级的起始分数须严格递增。
    std::vector<Score> thresholds{};
    bool operator==(const Rules&) const = default;
};

struct Change {
    Score before, after;
    std::size_t previous_level, level;
};

struct Snapshot {
    Rules rules;
    Score score;
    bool operator==(const Snapshot&) const = default;
};

class Reputation {
public:
    explicit Reputation(Rules rules, Score initial = 0);
    [[nodiscard]] Score score() const noexcept { return score_; }
    [[nodiscard]] std::size_t level() const noexcept;
    Change adjust(Score delta) noexcept;
    [[nodiscard]] Snapshot capture() const { return {rules_, score_}; }
    [[nodiscard]] bool restore(const Snapshot& snapshot) noexcept;

private:
    Rules rules_;
    Score score_;
};

} // namespace gamekit::reputation
