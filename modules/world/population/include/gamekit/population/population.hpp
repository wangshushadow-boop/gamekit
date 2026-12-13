#pragma once

#include <cstdint>
#include <map>
#include <optional>

namespace gamekit::population {

using JobId = std::uint64_t;
using Count = std::int64_t;

struct JobConfig {
    JobId id = 0;
    Count capacity = 0;
    bool operator==(const JobConfig&) const = default;
};

struct Job {
    Count capacity = 0;
    Count assigned = 0;
    bool operator==(const Job&) const = default;
};

struct PopulationStats {
    Count arrivals = 0;
    Count departures = 0;
    Count residents = 0;
    Count employed = 0;
    Count unemployed = 0;
    bool operator==(const PopulationStats&) const = default;
};

struct PopulationSnapshot {
    Count arrivals = 0;
    Count departures = 0;
    std::map<JobId, Job> jobs;
    bool operator==(const PopulationSnapshot&) const = default;
};

// 每个聚居地独立持有一份，宿主串行调用。查询按值返回。
class Population {
public:
    [[nodiscard]] PopulationStats stats() const noexcept;
    [[nodiscard]] std::optional<Job> job(JobId id) const noexcept;
    [[nodiscard]] bool move_in(Count count) noexcept;
    // 只允许未就业居民迁出。
    [[nodiscard]] bool move_out(Count count) noexcept;
    [[nodiscard]] std::optional<JobConfig> config(JobId id) const noexcept;
    [[nodiscard]] bool validate_config(const JobConfig& config) const noexcept;
    // 正容量新增或调整岗位，零容量移除空岗位。
    [[nodiscard]] bool apply_config(JobConfig config);
    [[nodiscard]] bool assign(JobId id, Count count) noexcept;
    [[nodiscard]] bool unassign(JobId id, Count count) noexcept;

    [[nodiscard]] PopulationSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(PopulationSnapshot snapshot);

private:
    PopulationSnapshot state_;
};

} // namespace gamekit::population
