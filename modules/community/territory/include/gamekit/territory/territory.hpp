#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>

namespace gamekit::territory {

using TerritoryId = std::uint64_t;
using OwnerId = std::uint64_t;

struct ContestConfig {
    TerritoryId id = 0;
    std::uint64_t target = 0;
    bool operator==(const ContestConfig&) const = default;
};

struct Contest {
    OwnerId challenger = 0;
    std::uint64_t target = 0;
    std::uint64_t progress = 0;
    bool operator==(const Contest&) const = default;
};

enum class ContestResult { rejected, progressed, captured };

struct TerritorySnapshot {
    std::map<TerritoryId, OwnerId> owners;
    std::map<TerritoryId, Contest> contests;
    bool operator==(const TerritorySnapshot&) const = default;
};

class TerritoryManager {
public:
    [[nodiscard]] OwnerId owner(TerritoryId id) const noexcept;
    [[nodiscard]] std::size_t owned_count(OwnerId owner) const noexcept;
    [[nodiscard]] bool claim(TerritoryId id, OwnerId owner);
    [[nodiscard]] bool release(TerritoryId id, OwnerId owner) noexcept;
    [[nodiscard]] bool transfer(TerritoryId id, OwnerId from, OwnerId to) noexcept;

    [[nodiscard]] std::optional<Contest> contest(TerritoryId id) const noexcept;
    [[nodiscard]] bool begin_contest(TerritoryId id, OwnerId challenger, std::uint64_t target);
    [[nodiscard]] std::optional<ContestConfig> config(TerritoryId id) const noexcept;
    [[nodiscard]] bool validate_config(const ContestConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(ContestConfig config) noexcept;
    [[nodiscard]] ContestResult advance_contest(TerritoryId id, OwnerId challenger, std::uint64_t amount);
    [[nodiscard]] bool cancel_contest(TerritoryId id, OwnerId challenger) noexcept;

    [[nodiscard]] TerritorySnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(TerritorySnapshot snapshot);

private:
    TerritorySnapshot state_;
};

} // namespace gamekit::territory
