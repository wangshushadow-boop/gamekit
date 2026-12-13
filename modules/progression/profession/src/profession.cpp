#include "gamekit/profession/profession.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace gamekit::profession {

ProfessionSet::ProfessionSet(std::vector<Definition> definitions) {
    if (definitions.empty()) throw std::invalid_argument("empty profession list");
    for (auto& [id, thresholds] : definitions) {
        if (id == 0 || state_.contains(id)) throw std::invalid_argument("invalid profession id");
        if (thresholds.empty()) throw std::invalid_argument("missing profession thresholds");
        Proficiency previous = 0;
        for (const auto threshold : thresholds) {
            if (threshold <= previous) throw std::invalid_argument("invalid profession threshold");
            previous = threshold;
        }
        state_.emplace(id, ProfessionSnapshot{std::move(thresholds), std::nullopt});
    }
}

bool ProfessionSet::learn(ProfessionId id) noexcept {
    const auto it = state_.find(id);
    if (it == state_.end() || it->second.proficiency) return false;
    it->second.proficiency = 0;
    return true;
}

bool ProfessionSet::practice(ProfessionId id, Proficiency amount) noexcept {
    const auto it = state_.find(id);
    if (it == state_.end() || !it->second.proficiency || amount <= 0) return false;
    auto& points = *it->second.proficiency;
    const auto cap = it->second.thresholds.back();
    if (points == cap) return false;
    // 先按剩余空间限制增量，避免加法溢出。
    points += std::min(amount, cap - points);
    return true;
}

std::optional<Progress> ProfessionSet::progress(ProfessionId id) const noexcept {
    const auto it = state_.find(id);
    if (it == state_.end() || !it->second.proficiency) return std::nullopt;
    const auto& [thresholds, points] = it->second;
    const auto next = std::upper_bound(thresholds.begin(), thresholds.end(), *points);
    return Progress{*points, static_cast<std::size_t>(next - thresholds.begin())};
}

bool ProfessionSet::restore(const Snapshot& snapshot) noexcept {
    if (snapshot.size() != state_.size()) return false;
    // 校验全部职业后才写入熟练度，避免部分恢复。
    for (const auto& [id, entry] : snapshot) {
        const auto it = state_.find(id);
        if (it == state_.end() || it->second.thresholds != entry.thresholds) return false;
        if (entry.proficiency && (*entry.proficiency < 0 || *entry.proficiency > entry.thresholds.back()))
            return false;
    }
    for (const auto& [id, entry] : snapshot) state_.at(id).proficiency = entry.proficiency;
    return true;
}

} // namespace gamekit::profession
