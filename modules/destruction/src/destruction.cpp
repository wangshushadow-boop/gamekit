#include "gamekit/destruction/destruction.hpp"
#include <algorithm>

namespace gamekit::destruction {

bool DamageTracker::add(PartId id, std::int64_t durability) {
    return id != 0 && durability > 0 && durability_.emplace(id, durability).second;
}

std::optional<std::int64_t> DamageTracker::durability(PartId id) const noexcept {
    const auto it = durability_.find(id);
    if (it == durability_.end()) return std::nullopt;
    return it->second;
}

std::optional<std::vector<PartId>> DamageTracker::apply_damage(
    std::span<const PartId> affected, std::int64_t amount) {
    if (amount <= 0) return std::nullopt;
    std::vector<PartId> ids(affected.begin(), affected.end());
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

    // 先校验整批并预留结果空间，再修改耐久。
    for (const auto id : ids)
        if (!durability_.contains(id)) return std::nullopt;
    std::vector<PartId> failed;
    failed.reserve(ids.size());
    for (const auto id : ids) {
        auto& remaining = durability_.at(id);
        if (remaining == 0) continue;
        remaining -= std::min(remaining, amount);
        if (remaining == 0) failed.push_back(id);
    }
    return failed;
}

bool DamageTracker::restore(DamageSnapshot snapshot) {
    for (const auto& [id, remaining] : snapshot)
        if (id == 0 || remaining < 0) return false;
    durability_.swap(snapshot);
    return true;
}

} // namespace gamekit::destruction
