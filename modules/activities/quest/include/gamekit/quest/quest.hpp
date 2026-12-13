#pragma once

#include <cstdint>
#include <optional>

namespace gamekit::quest {

using Tick = std::uint64_t;
using AttemptId = std::uint64_t;

enum class Status { initial, active, abandoned, completed };

struct Config {
    std::uint64_t max_completions = 1;
    Tick cooldown = 0;
    bool operator==(const Config&) const = default;
};

class Quest {
public:
    struct Snapshot {
        std::uint64_t max_completions;
        Tick cooldown;
        Status status = Status::initial;
        AttemptId attempt = 0;
        std::uint64_t completions = 0;
        Tick changed_at = 0;
        bool operator==(const Snapshot&) const = default;
    };

    // 完成次数上限为零时允许无限重复，冷却从完成时开始计算。
    explicit Quest(std::uint64_t max_completions = 1, Tick cooldown = 0) noexcept
        : state_{max_completions, cooldown} {}

    [[nodiscard]] Config config() const noexcept { return {state_.max_completions, state_.cooldown}; }
    [[nodiscard]] bool validate_config(const Config& config) const noexcept;
    [[nodiscard]] bool apply_config(Config config) noexcept;
    [[nodiscard]] Status status() const noexcept { return state_.status; }
    [[nodiscard]] std::uint64_t completions() const noexcept { return state_.completions; }
    [[nodiscard]] bool available(Tick now) const noexcept;
    [[nodiscard]] std::optional<AttemptId> accept(Tick now) noexcept;
    [[nodiscard]] bool abandon(AttemptId attempt, Tick now) noexcept;
    [[nodiscard]] bool complete(AttemptId attempt, bool conditions_met, Tick now) noexcept;
    [[nodiscard]] Snapshot capture() const noexcept { return state_; }
    [[nodiscard]] bool restore(const Snapshot& saved) noexcept;

private:
    [[nodiscard]] bool active_at(AttemptId attempt, Tick now) const noexcept;
    Snapshot state_;
};

} // namespace gamekit::quest
