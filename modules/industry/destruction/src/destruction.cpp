#include "gamekit/destruction/destruction.hpp"
#include <algorithm>

namespace gamekit::destruction {

bool DamageTracker::add(PartId id, std::int64_t durability) {
    return id != 0 && durability > 0 &&
           durability_.emplace(id, PartDurability{durability, durability}).second;
}

std::optional<std::int64_t> DamageTracker::durability(PartId id) const noexcept {
    const auto it = durability_.find(id);
    if (it == durability_.end()) return std::nullopt;
    return it->second.remaining;
}

std::optional<std::int64_t> DamageTracker::repair(PartId id, std::int64_t amount) noexcept {
    const auto it = durability_.find(id);
    if (amount <= 0 || it == durability_.end() || it->second.remaining == 0) return std::nullopt;
    auto& part = it->second;
    // 先限制增量，避免大额维修在封顶前溢出。
    const auto repaired = std::min(amount, part.maximum - part.remaining);
    part.remaining += repaired;
    return repaired;
}

std::optional<std::vector<PartId>> DamageTracker::apply_damage(
    std::span<const DamageBatch> batches) {
    struct Hit {
        DamageSnapshot::iterator part;
        std::int64_t amount;
    };
    // 先校验全部批次，只记录命中的构件。提交期间不增删构件，迭代器始终有效。
    std::vector<Hit> hits;
    std::vector<PartId> ids;
    for (const auto& [affected, amount] : batches) {
        if (amount <= 0) return std::nullopt;
        ids.assign(affected.begin(), affected.end());
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        for (const auto id : ids) {
            const auto it = durability_.find(id);
            if (it == durability_.end()) return std::nullopt;
            hits.push_back({it, amount});
        }
    }

    std::vector<PartId> failed;
    failed.reserve(std::min(hits.size(), durability_.size()));
    for (const auto& [part, amount] : hits) {
        auto& remaining = part->second.remaining;
        if (remaining == 0) continue;
        remaining -= std::min(remaining, amount);
        if (remaining == 0) failed.push_back(part->first);
    }
    return failed;
}

bool DamageTracker::restore(DamageSnapshot snapshot) {
    for (const auto& [id, part] : snapshot)
        if (id == 0 || part.maximum <= 0 || part.remaining < 0 || part.remaining > part.maximum)
            return false;
    durability_.swap(snapshot);
    return true;
}

} // namespace gamekit::destruction
