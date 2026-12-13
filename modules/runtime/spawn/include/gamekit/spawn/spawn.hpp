#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace gamekit::spawn {

using PointId = std::uint64_t;
using EntryId = std::uint64_t;
using Tick = std::uint64_t;

struct PointSearch {
    std::uint32_t max_attempts;
    std::uint32_t preferred_attempts = 0;
};

struct Attempt {
    std::uint32_t index;
    bool preferred;
};

// 回调按需生成并检查候选，返回 std::optional<T>。成功后不再消耗宿主的随机样本。
template<class Candidate>
[[nodiscard]] auto find_point(PointSearch search, Candidate&& candidate) {
    for (std::uint32_t i = 0; i < search.max_attempts; ++i) {
        auto result = candidate(Attempt{i, i < search.preferred_attempts});
        if (result) return result;
    }
    return decltype(candidate(Attempt{})){};
}

[[nodiscard]] bool fits_capacity(std::uint32_t active, std::uint32_t count, std::uint32_t limit) noexcept;

struct PointConfig {
    Tick respawn_delay;
    bool operator==(const PointConfig&) const = default;
};

struct PointSnapshot {
    Tick respawn_delay;
    EntryId entry = 0;
    Tick ready_at = 0;
    bool operator==(const PointSnapshot&) const = default;
};

class SpawnPoint {
public:
    explicit SpawnPoint(Tick respawn_delay) : state_{respawn_delay} {}
    [[nodiscard]] PointConfig config() const noexcept { return {state_.respawn_delay}; }
    // 任意非负延迟均有效，实际释放时再检查截止刻度是否溢出。
    [[nodiscard]] bool validate_config(const PointConfig&) const noexcept { return true; }
    [[nodiscard]] bool apply_config(PointConfig config) noexcept;
    [[nodiscard]] bool available(Tick now) const noexcept;
    [[nodiscard]] bool occupy(EntryId entry, Tick now) noexcept;
    [[nodiscard]] bool release(Tick now) noexcept;
    [[nodiscard]] PointSnapshot capture() const noexcept { return state_; }
    [[nodiscard]] bool restore(const PointSnapshot& snapshot) noexcept;
private:
    PointSnapshot state_;
};

struct PointRule {
    PointId id;
    Tick respawn_delay;
    bool operator==(const PointRule&) const = default;
};

struct SpawnEntry {
    EntryId id;
    std::uint32_t weight;
    bool operator==(const SpawnEntry&) const = default;
};

struct PoolConfig {
    std::uint32_t max_active;
    std::vector<SpawnEntry> entries;
    std::vector<PointRule> points;
    bool operator==(const PoolConfig&) const = default;
};

struct PoolSnapshot {
    std::uint32_t max_active;
    std::vector<SpawnEntry> entries;
    std::map<PointId, PointSnapshot> points;
    bool operator==(const PoolSnapshot&) const = default;
};

class SpawnPool {
public:
    SpawnPool(std::uint32_t max_active, std::vector<SpawnEntry> entries, const std::vector<PointRule>& points);
    [[nodiscard]] PoolConfig config() const;
    [[nodiscard]] bool validate_config(const PoolConfig& config) const;
    [[nodiscard]] bool apply_config(PoolConfig config);
    [[nodiscard]] std::optional<EntryId> choose(double sample) const noexcept;
    [[nodiscard]] bool available(PointId point, Tick now) const noexcept;
    [[nodiscard]] bool occupy(PointId point, EntryId entry, Tick now) noexcept;
    [[nodiscard]] bool release(PointId point, Tick now) noexcept;
    [[nodiscard]] std::uint32_t active() const noexcept { return active_; }
    [[nodiscard]] PoolSnapshot capture() const;
    [[nodiscard]] bool restore(const PoolSnapshot& snapshot);
private:
    [[nodiscard]] bool has_entry(EntryId entry) const noexcept;
    std::uint32_t max_active_;
    std::uint32_t active_ = 0;
    std::vector<SpawnEntry> entries_;
    std::uint64_t total_weight_ = 0;
    std::map<PointId, SpawnPoint> points_;
};

} // namespace gamekit::spawn
