#pragma once

#include "gamekit/territory/territory.hpp"
#include <vector>

namespace gamekit::territory {

using RoundId = std::uint64_t;
using ParticipantId = std::uint64_t;
using Tick = std::uint64_t;

struct ControlConfig {
    std::uint64_t target = 0;
    Tick duration = 0;
    bool operator==(const ControlConfig&) const = default;
};

struct ControlContest {
    RoundId round = 0;
    ControlConfig config;
    std::map<ParticipantId, std::uint64_t> progress;
    bool operator==(const ControlContest&) const = default;
};

struct Control {
    RoundId round = 0;
    ParticipantId controller = 0;
    Tick expires_at = 0;
    bool operator==(const Control&) const = default;
};

struct ControlSnapshot {
    Tick now = 0;
    std::map<TerritoryId, RoundId> last_round;
    std::map<TerritoryId, ControlContest> contests;
    std::map<TerritoryId, Control> controls;
    bool operator==(const ControlSnapshot&) const = default;
};

// 宿主串行调用。每个据点独立编号轮次，临时控制不读写永久产权。
class ControlManager {
public:
    // 先推进绝对刻度，再处理该刻度的争夺。到期刻度已无控制权。
    [[nodiscard]] bool advance(Tick now) noexcept;
    [[nodiscard]] std::optional<Control> control(TerritoryId id) const noexcept;
    [[nodiscard]] std::optional<ControlContest> contest(TerritoryId id) const;

    [[nodiscard]] bool begin_contest(TerritoryId id, RoundId round, ControlConfig config,
                                     const std::vector<ParticipantId>& participants);
    [[nodiscard]] std::optional<ControlConfig> config(TerritoryId id, RoundId round) const noexcept;
    [[nodiscard]] bool validate_config(TerritoryId id, RoundId round, ControlConfig config) const noexcept;
    [[nodiscard]] bool apply_config(TerritoryId id, RoundId round, ControlConfig config) noexcept;
    [[nodiscard]] ContestResult advance_contest(TerritoryId id, RoundId round,
                                                ParticipantId participant, std::uint64_t amount);
    [[nodiscard]] bool cancel_contest(TerritoryId id, RoundId round) noexcept;

    [[nodiscard]] ControlSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(ControlSnapshot snapshot);

private:
    ControlSnapshot state_;
};

} // namespace gamekit::territory
