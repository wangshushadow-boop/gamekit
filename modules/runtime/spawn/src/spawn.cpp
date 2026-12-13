#include "gamekit/spawn/spawn.hpp"
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace gamekit::spawn {

namespace {
std::uint64_t checked_weight(const std::vector<SpawnEntry>& entries) noexcept {
    std::uint64_t total = 0;
    for (const auto& entry : entries) {
        if (!entry.weight || entry.weight > std::numeric_limits<std::uint64_t>::max() - total) return 0;
        total += entry.weight;
    }
    return total;
}
} // namespace

bool fits_capacity(std::uint32_t active, std::uint32_t count, std::uint32_t limit) noexcept {
    return active <= limit && count <= limit - active;
}

bool SpawnPoint::apply_config(PointConfig config) noexcept {
    if (!validate_config(config)) return false;
    state_.respawn_delay = config.respawn_delay;
    return true;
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
    // 已开始的冷却沿用释放时的延迟，不能从当前规则推断其截止刻度。
    if (snapshot.ready_at && snapshot.entry) return false;
    state_ = snapshot;
    return true;
}

SpawnPool::SpawnPool(std::uint32_t max_active, std::vector<SpawnEntry> entries, const std::vector<PointRule>& points)
    : max_active_(max_active), entries_(std::move(entries)) {
    if (!max_active_ || max_active_ > points.size() || entries_.empty())
        throw std::invalid_argument("invalid spawn pool size");
    total_weight_ = checked_weight(entries_);
    if (!total_weight_) throw std::invalid_argument("invalid spawn weight");
    for (const auto& point : points) {
        if (!point.id || !points_.try_emplace(point.id, point.respawn_delay).second)
            throw std::invalid_argument("invalid spawn point");
    }
    std::set<EntryId> ids;
    for (const auto& entry : entries_) {
        if (!entry.id || !ids.insert(entry.id).second)
            throw std::invalid_argument("invalid spawn entry");
    }
}

PoolConfig SpawnPool::config() const {
    PoolConfig result{max_active_, entries_, {}};
    result.points.reserve(points_.size());
    for (const auto& [id, point] : points_) result.points.push_back({id, point.config().respawn_delay});
    return result;
}

bool SpawnPool::validate_config(const PoolConfig& config) const {
    if (!config.max_active || config.max_active > points_.size() ||
        config.entries.size() != entries_.size() || config.points.size() != points_.size() ||
        !checked_weight(config.entries)) return false;
    // 抽取顺序与点号集合在构造后固定。
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].id != config.entries[i].id) return false;
    std::set<PointId> ids;
    for (const auto& rule : config.points) {
        const auto it = points_.find(rule.id);
        if (it == points_.end() || !ids.insert(rule.id).second ||
            !it->second.validate_config({rule.respawn_delay})) return false;
    }
    return true;
}

bool SpawnPool::apply_config(PoolConfig config) {
    if (!validate_config(config)) return false;
    max_active_ = config.max_active;
    entries_ = std::move(config.entries);
    total_weight_ = checked_weight(entries_);
    for (const auto& rule : config.points)
        (void)points_.at(rule.id).apply_config({rule.respawn_delay});
    return true;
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
            // 下调上限只限制新占用，快照中的占用数可能暂时高于上限。
            if (!has_entry(state.entry) || active == std::numeric_limits<std::uint32_t>::max()) return false;
            ++active;
        }
    }
    points_.swap(restored);
    active_ = active;
    return true;
}

} // namespace gamekit::spawn
