#include "gamekit/territory/territory.hpp"
#include <utility>

namespace gamekit::territory {

OwnerId TerritoryManager::owner(TerritoryId id) const noexcept {
    const auto it = state_.owners.find(id);
    return it == state_.owners.end() ? 0 : it->second;
}

std::size_t TerritoryManager::owned_count(OwnerId owner) const noexcept {
    std::size_t count = 0;
    for (const auto& [id, current] : state_.owners)
        if (current == owner) ++count;
    return count;
}

bool TerritoryManager::claim(TerritoryId id, OwnerId owner) {
    if (!id || !owner || !state_.owners.emplace(id, owner).second) return false;
    state_.contests.erase(id);
    return true;
}

bool TerritoryManager::release(TerritoryId id, OwnerId owner) noexcept {
    const auto it = state_.owners.find(id);
    if (it == state_.owners.end() || it->second != owner) return false;
    state_.owners.erase(it);
    state_.contests.erase(id);
    return true;
}

bool TerritoryManager::transfer(TerritoryId id, OwnerId from, OwnerId to) noexcept {
    const auto it = state_.owners.find(id);
    if (it == state_.owners.end() || it->second != from || !to || from == to) return false;
    it->second = to;
    state_.contests.erase(id);
    return true;
}

std::optional<Contest> TerritoryManager::contest(TerritoryId id) const noexcept {
    const auto it = state_.contests.find(id);
    if (it == state_.contests.end()) return std::nullopt;
    return it->second;
}

bool TerritoryManager::begin_contest(TerritoryId id, OwnerId challenger, std::uint64_t target) {
    if (!id || !challenger || !target || owner(id) == challenger) return false;
    return state_.contests.emplace(id, Contest{challenger, target}).second;
}

std::optional<ContestConfig> TerritoryManager::config(TerritoryId id) const noexcept {
    const auto current = contest(id);
    if (!current) return std::nullopt;
    return ContestConfig{id, current->target};
}

bool TerritoryManager::validate_config(const ContestConfig& config) const noexcept {
    const auto current = contest(config.id);
    // 只有推进争夺才能易主，调低目标后仍须保留未完成的进度。
    return current && config.target > current->progress;
}

bool TerritoryManager::apply_config(ContestConfig config) noexcept {
    if (!validate_config(config)) return false;
    state_.contests.at(config.id).target = config.target;
    return true;
}

ContestResult TerritoryManager::advance_contest(TerritoryId id, OwnerId challenger, std::uint64_t amount) {
    const auto it = state_.contests.find(id);
    if (!amount || it == state_.contests.end() || it->second.challenger != challenger)
        return ContestResult::rejected;
    auto& contest = it->second;
    // 先比较剩余进度，避免大额增量相加溢出。
    if (amount < contest.target - contest.progress) {
        contest.progress += amount;
        return ContestResult::progressed;
    }
    state_.owners.insert_or_assign(id, challenger);
    state_.contests.erase(it);
    return ContestResult::captured;
}

bool TerritoryManager::cancel_contest(TerritoryId id, OwnerId challenger) noexcept {
    const auto it = state_.contests.find(id);
    if (it == state_.contests.end() || it->second.challenger != challenger) return false;
    state_.contests.erase(it);
    return true;
}

bool TerritoryManager::restore(TerritorySnapshot snapshot) {
    for (const auto& [id, owner] : snapshot.owners)
        if (!id || !owner) return false;
    for (const auto& [id, contest] : snapshot.contests) {
        if (!id || !contest.challenger || contest.progress >= contest.target) return false;
        const auto owner = snapshot.owners.find(id);
        if (owner != snapshot.owners.end() && owner->second == contest.challenger) return false;
    }
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::territory
