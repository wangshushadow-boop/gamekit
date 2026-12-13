#include "gamekit/profession/profession.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace gamekit::profession {
namespace {

bool valid_thresholds(const std::vector<Proficiency>& thresholds) noexcept {
    Proficiency previous = 0;
    for (const auto threshold : thresholds) {
        if (threshold <= previous) return false;
        previous = threshold;
    }
    return !thresholds.empty();
}

} // namespace

ProfessionSet::ProfessionSet(std::vector<Definition> definitions) {
    if (definitions.empty()) throw std::invalid_argument("empty profession list");
    for (auto& [id, thresholds] : definitions) {
        if (id == 0 || state_.contains(id)) throw std::invalid_argument("invalid profession id");
        if (!valid_thresholds(thresholds)) throw std::invalid_argument("invalid profession thresholds");
        state_.emplace(id, ProfessionSnapshot{std::move(thresholds), std::nullopt});
    }
}

std::optional<Definition> ProfessionSet::config(ProfessionId id) const {
    const auto it = state_.find(id);
    if (it == state_.end()) return std::nullopt;
    return Definition{id, it->second.thresholds};
}

bool ProfessionSet::validate_config(const Definition& definition) const noexcept {
    const auto it = state_.find(definition.id);
    if (it == state_.end() || !valid_thresholds(definition.thresholds)) return false;
    // 调整等级门槛不能截断已有熟练度。
    return it->second.proficiency.value_or(0) <= definition.thresholds.back();
}

bool ProfessionSet::apply_config(Definition definition) noexcept {
    if (!validate_config(definition)) return false;
    state_.at(definition.id).thresholds = std::move(definition.thresholds);
    return true;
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
