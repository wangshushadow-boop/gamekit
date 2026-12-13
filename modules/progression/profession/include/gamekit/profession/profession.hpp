#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace gamekit::profession {

using ProfessionId = std::uint64_t;
using Proficiency = std::int64_t;

struct Definition {
    ProfessionId id;
    std::vector<Proficiency> thresholds;
};

struct Progress {
    Proficiency proficiency;
    std::size_t level;
    bool operator==(const Progress&) const = default;
};

struct ProfessionSnapshot {
    std::vector<Proficiency> thresholds;
    std::optional<Proficiency> proficiency; // 未学习与已学习但未练习分别用空值和 0 表示。
    bool operator==(const ProfessionSnapshot&) const = default;
};

using Snapshot = std::map<ProfessionId, ProfessionSnapshot>;

class ProfessionSet {
public:
    explicit ProfessionSet(std::vector<Definition> definitions);
    [[nodiscard]] std::optional<Definition> config(ProfessionId id) const;
    [[nodiscard]] bool validate_config(const Definition& definition) const noexcept;
    [[nodiscard]] bool apply_config(Definition definition) noexcept;

    [[nodiscard]] bool learn(ProfessionId id) noexcept;
    [[nodiscard]] bool practice(ProfessionId id, Proficiency amount) noexcept;
    [[nodiscard]] std::optional<Progress> progress(ProfessionId id) const noexcept;

    [[nodiscard]] Snapshot capture() const { return state_; }
    [[nodiscard]] bool restore(const Snapshot& snapshot) noexcept;

private:
    Snapshot state_;
};

} // namespace gamekit::profession
