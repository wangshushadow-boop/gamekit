#pragma once

#include <cstdint>

namespace gamekit::instance {

using InstanceId = std::uint64_t;
using PartyId = std::uint64_t;

struct RunId {
    InstanceId instance = 0;
    std::uint64_t generation = 0;
    bool operator==(const RunId&) const = default;
};

struct ChallengeConfig {
    std::uint32_t stages = 0;
};

struct ChallengeSnapshot {
    RunId run;
    std::uint32_t stages = 0;
    PartyId party = 0;
    std::uint32_t cleared = 0;
    bool operator==(const ChallengeSnapshot&) const = default;
};

enum class AdvanceResult { rejected, progressed, completed };

class Challenge {
public:
    Challenge(InstanceId instance, std::uint32_t stages);

    [[nodiscard]] ChallengeConfig config() const noexcept { return {state_.stages}; }
    [[nodiscard]] bool validate_config(const ChallengeConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(ChallengeConfig config) noexcept;

    [[nodiscard]] RunId run() const noexcept { return state_.run; }
    [[nodiscard]] PartyId party() const noexcept { return state_.party; }
    [[nodiscard]] std::uint32_t cleared() const noexcept { return state_.cleared; }
    [[nodiscard]] bool completed() const noexcept { return cleared() == state_.stages; }

    [[nodiscard]] bool admit(RunId id, PartyId party, bool eligible) noexcept;
    [[nodiscard]] AdvanceResult advance(RunId id, PartyId party, std::uint32_t stage) noexcept;
    [[nodiscard]] bool reset(RunId id) noexcept;

    [[nodiscard]] ChallengeSnapshot capture() const noexcept { return state_; }
    [[nodiscard]] bool restore(ChallengeSnapshot snapshot) noexcept;

private:
    ChallengeSnapshot state_;
};

} // namespace gamekit::instance
