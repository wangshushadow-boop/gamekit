#include "gamekit/population/population.hpp"
#include <limits>
#include <utility>

namespace gamekit::population {

PopulationStats Population::stats() const noexcept {
    const Count residents = state_.arrivals - state_.departures;
    Count employed = 0;
    for (const auto& [id, job] : state_.jobs) employed += job.assigned;
    return {state_.arrivals, state_.departures, residents, employed, residents - employed};
}

std::optional<Job> Population::job(JobId id) const noexcept {
    const auto it = state_.jobs.find(id);
    if (it == state_.jobs.end()) return std::nullopt;
    return it->second;
}

bool Population::move_in(Count count) noexcept {
    if (count <= 0 || count > std::numeric_limits<Count>::max() - state_.arrivals) return false;
    state_.arrivals += count;
    return true;
}

bool Population::move_out(Count count) noexcept {
    if (count <= 0 || count > stats().unemployed) return false;
    state_.departures += count;
    return true;
}

bool Population::set_capacity(JobId id, Count capacity) {
    if (!id || capacity < 0) return false;
    const auto it = state_.jobs.find(id);
    if (it != state_.jobs.end() && capacity < it->second.assigned) return false;
    if (capacity == 0) state_.jobs.erase(id);
    else state_.jobs[id].capacity = capacity;
    return true;
}

bool Population::assign(JobId id, Count count) noexcept {
    const auto it = state_.jobs.find(id);
    if (count <= 0 || it == state_.jobs.end()) return false;
    auto& job = it->second;
    if (count > job.capacity - job.assigned || count > stats().unemployed) return false;
    job.assigned += count;
    return true;
}

bool Population::unassign(JobId id, Count count) noexcept {
    const auto it = state_.jobs.find(id);
    if (count <= 0 || it == state_.jobs.end() || count > it->second.assigned) return false;
    it->second.assigned -= count;
    return true;
}

bool Population::restore(PopulationSnapshot snapshot) {
    if (snapshot.departures < 0 || snapshot.arrivals < snapshot.departures) return false;
    // 从可用人数逐项扣减，避免非法快照中的在岗人数相加溢出。
    Count remaining = snapshot.arrivals - snapshot.departures;
    for (const auto& [id, job] : snapshot.jobs) {
        if (!id || job.capacity <= 0 || job.assigned < 0 ||
            job.assigned > job.capacity || job.assigned > remaining) return false;
        remaining -= job.assigned;
    }
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::population
