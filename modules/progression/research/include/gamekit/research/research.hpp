#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace gamekit::research {

using TechnologyId = std::uint64_t;
using Points = std::uint64_t;

struct Technology {
    TechnologyId id = 0;
    Points required = 0;
    std::vector<TechnologyId> prerequisites{};
    bool operator==(const Technology&) const = default;
};

struct Progress {
    Points points;
    Points required;
    bool can_research;
    [[nodiscard]] bool unlocked() const noexcept { return points == required; }
};

enum class AdvanceResult { rejected, progressed, unlocked };

struct Snapshot {
    std::vector<Technology> technologies;
    std::vector<Points> points;
    bool operator==(const Snapshot&) const = default;
};

class ResearchTree {
public:
    explicit ResearchTree(std::vector<Technology> technologies);
    [[nodiscard]] std::optional<Technology> config(TechnologyId id) const;
    [[nodiscard]] bool validate_config(const Technology& technology) const;
    [[nodiscard]] bool apply_config(Technology technology);
    [[nodiscard]] std::optional<Progress> progress(TechnologyId id) const noexcept;
    [[nodiscard]] AdvanceResult advance(TechnologyId id, Points amount) noexcept;
    [[nodiscard]] Snapshot capture() const { return state_; }
    [[nodiscard]] bool restore(const Snapshot& snapshot);

private:
    [[nodiscard]] bool valid_prerequisites(const Technology* replacement = nullptr) const;
    [[nodiscard]] bool prerequisites_met(const Technology& technology,
                                         const std::vector<Points>& points) const noexcept;
    Snapshot state_;
    std::map<TechnologyId, std::size_t> indices_;
};

} // namespace gamekit::research
