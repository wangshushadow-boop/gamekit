#include "gamekit/territory/control.hpp"
#include <limits>
#include <utility>

namespace gamekit::territory {
namespace {

bool valid_contest(const ControlContest& contest, ControlConfig config) noexcept {
    if (!config.duration || contest.progress.empty()) return false;
    for (const auto& [participant, progress] : contest.progress)
        if (!participant || progress >= config.target) return false;
    return true;
}

} // namespace

bool ControlManager::advance(Tick now) noexcept {
    if (now < state_.now) return false;
    // 到期只清除控制权，下一轮争夺和已用轮次均保留。
    std::erase_if(state_.controls, [now](const auto& entry) { return entry.second.expires_at <= now; });
    state_.now = now;
    return true;
}

std::optional<Control> ControlManager::control(TerritoryId id) const noexcept {
    const auto it = state_.controls.find(id);
    if (it == state_.controls.end()) return std::nullopt;
    return it->second;
}

std::optional<ControlContest> ControlManager::contest(TerritoryId id) const {
    const auto it = state_.contests.find(id);
    if (it == state_.contests.end()) return std::nullopt;
    return it->second;
}

bool ControlManager::begin_contest(TerritoryId id, RoundId round, ControlConfig config,
                                   const std::vector<ParticipantId>& participants) {
    const auto last = state_.last_round.find(id);
    if (!id || !round || state_.contests.contains(id) ||
        (last != state_.last_round.end() && round <= last->second)) return false;

    ControlContest contest{round, config, {}};
    for (auto participant : participants)
        if (!contest.progress.emplace(participant, 0).second) return false;
    if (!valid_contest(contest, config)) return false;
    state_.contests.emplace(id, std::move(contest));
    state_.last_round.insert_or_assign(id, round);
    return true;
}

std::optional<ControlConfig> ControlManager::config(TerritoryId id, RoundId round) const noexcept {
    const auto it = state_.contests.find(id);
    if (it == state_.contests.end() || it->second.round != round) return std::nullopt;
    return it->second.config;
}

bool ControlManager::validate_config(TerritoryId id, RoundId round, ControlConfig config) const noexcept {
    const auto it = state_.contests.find(id);
    return it != state_.contests.end() && it->second.round == round && valid_contest(it->second, config);
}

bool ControlManager::apply_config(TerritoryId id, RoundId round, ControlConfig config) noexcept {
    if (!validate_config(id, round, config)) return false;
    state_.contests.at(id).config = config;
    return true;
}

ContestResult ControlManager::advance_contest(TerritoryId id, RoundId round,
                                              ParticipantId participant, std::uint64_t amount) {
    const auto it = state_.contests.find(id);
    if (!amount || it == state_.contests.end() || it->second.round != round) return ContestResult::rejected;
    auto& contest = it->second;
    const auto progress = contest.progress.find(participant);
    if (progress == contest.progress.end()) return ContestResult::rejected;
    if (amount < contest.config.target - progress->second) {
        progress->second += amount;
        return ContestResult::progressed;
    }
    // 先确认期限可表示，再替换旧控制权并关闭整轮，后续请求无法重复获胜。
    if (contest.config.duration > std::numeric_limits<Tick>::max() - state_.now) return ContestResult::rejected;
    state_.controls.insert_or_assign(id, Control{round, participant, state_.now + contest.config.duration});
    state_.contests.erase(it);
    return ContestResult::captured;
}

bool ControlManager::cancel_contest(TerritoryId id, RoundId round) noexcept {
    const auto it = state_.contests.find(id);
    if (it == state_.contests.end() || it->second.round != round) return false;
    state_.contests.erase(it);
    return true;
}

bool ControlManager::restore(ControlSnapshot snapshot) {
    for (const auto& [id, round] : snapshot.last_round)
        if (!id || !round) return false;
    for (const auto& [id, contest] : snapshot.contests) {
        const auto last = snapshot.last_round.find(id);
        if (last == snapshot.last_round.end() || last->second != contest.round ||
            !valid_contest(contest, contest.config)) return false;
    }
    for (const auto& [id, control] : snapshot.controls) {
        const auto last = snapshot.last_round.find(id);
        if (!control.controller || !control.round || control.expires_at <= snapshot.now ||
            last == snapshot.last_round.end() || control.round > last->second) return false;
        // 旧轮控制可与新轮争夺并存，当前轮不能既在争夺又已决出胜方。
        if (control.round == last->second && snapshot.contests.contains(id)) return false;
    }
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::territory
