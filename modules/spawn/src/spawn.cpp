#include "gamekit/spawn/spawn.hpp"
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace gamekit::spawn {

bool fits_capacity(std::uint32_t active, std::uint32_t count, std::uint32_t limit) noexcept {
    return active <= limit && count <= limit - active;
}

bool SpawnPoint::available(Tick now) const noexcept {
    return state_.entry == 0 && now >= state_.ready_at;
}

bool SpawnPoint::occupy(EntryId entry, Tick now) noexcept {
    if (!entry || !available(now)) return false;
    state_.entry = entry;
    state_.ready_at = 0;
    return true;
}

bool SpawnPoint::release(Tick now) noexcept {
    if (!state_.entry || state_.respawn_delay > std::numeric_limits<Tick>::max() - now) return false;
    state_.entry = 0;
    state_.ready_at = now + state_.respawn_delay;
    return true;
}

bool SpawnPoint::restore(const PointSnapshot& snapshot) noexcept {
    if (snapshot.respawn_delay != state_.respawn_delay) return false;
    if (snapshot.ready_at && (snapshot.entry || snapshot.ready_at < snapshot.respawn_delay)) return false;
    state_ = snapshot;
    return true;
}

SpawnPool::SpawnPool(std::uint32_t max_active, std::vector<SpawnEntry> entries, const std::vector<PointRule>& points)
    : max_active_(max_active), entries_(std::move(entries)) {
    if (!max_active_ || max_active_ > points.size() || entries_.empty())
        throw std::invalid_argument("invalid spawn pool size");
    for (const auto& point : points) {
        if (!point.id || !points_.try_emplace(point.id, point.respawn_delay).second)
            throw std::invalid_argument("invalid spawn point");
    }
    std::set<EntryId> ids;
    for (const auto& entry : entries_) {
        if (!entry.id || !entry.weight || !ids.insert(entry.id).second ||
            entry.weight > std::numeric_limits<std::uint64_t>::max() - total_weight_)
            throw std::invalid_argument("invalid spawn entry");
        total_weight_ += entry.weight;
    }
}

std::optional<EntryId> SpawnPool::choose(double sample) const noexcept {
    if (!(sample >= 0 && sample < 1)) return std::nullopt;
    const double target = sample * static_cast<double>(total_weight_);
    std::uint64_t end = 0;
    for (const auto& entry : entries_) {
        end += entry.weight;
        if (target < static_cast<double>(end)) return entry.id;
    }
    return std::nullopt;
}

bool SpawnPool::has_entry(EntryId entry) const noexcept {
    return std::any_of(entries_.begin(), entries_.end(), [entry](const auto& e) { return e.id == entry; });
}

bool SpawnPool::available(PointId point, Tick now) const noexcept {
    const auto it = points_.find(point);
    return active_ < max_active_ && it != points_.end() && it->second.available(now);
}

bool SpawnPool::occupy(PointId point, EntryId entry, Tick now) noexcept {
    const auto it = points_.find(point);
    if (!fits_capacity(active_, 1, max_active_) || it == points_.end() || !has_entry(entry) ||
        !it->second.occupy(entry, now)) return false;
    ++active_;
    return true;
}

bool SpawnPool::release(PointId point, Tick now) noexcept {
    const auto it = points_.find(point);
    if (it == points_.end() || !it->second.release(now)) return false;
    --active_;
    return true;
}

PoolSnapshot SpawnPool::capture() const {
    PoolSnapshot snapshot{max_active_, entries_, {}};
    for (const auto& [id, point] : points_) snapshot.points.emplace(id, point.capture());
    return snapshot;
}

bool SpawnPool::restore(const PoolSnapshot& snapshot) {
    if (snapshot.max_active != max_active_ || snapshot.entries != entries_ || snapshot.points.size() != points_.size())
        return false;
    // 先在副本中检查整池，计数从占用记录重建。
    auto restored = points_;
    std::uint32_t active = 0;
    for (const auto& [id, state] : snapshot.points) {
        auto it = restored.find(id);
        if (it == restored.end() || !it->second.restore(state)) return false;
        if (state.entry) {
            if (!has_entry(state.entry) || active == max_active_) return false;
            ++active;
        }
    }
    points_.swap(restored);
    active_ = active;
    return true;
}

} // namespace gamekit::spawn
