#include "gamekit/interest/interest.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace gamekit::interest {

void select_updates(std::vector<DueUpdate>& due, std::size_t budget, Tick priority_bonus,
                    EntityId observer) {
    const auto order = [&](const DueUpdate& row) {
        const Tick bonus = row.priority ? std::min(priority_bonus, row.deadline) : 0;
        return std::tuple{row.id != observer, row.deadline - bonus, !row.priority, row.period, row.id};
    };
    std::sort(due.begin(), due.end(), [&](const auto& a, const auto& b) { return order(a) < order(b); });
    if (due.size() > budget) due.resize(budget);
}

Delta SubscriptionSet::select(const Rules& rules, EntityId observer, Tick now,
                              std::span<const Candidate> candidates) {
    if (!(0 <= rules.near_distance && rules.near_distance <= rules.mid_distance &&
          rules.mid_distance <= rules.enter_distance && rules.enter_distance <= rules.leave_distance &&
          std::isfinite(rules.leave_distance) && rules.near_ticks > 0 &&
          rules.near_ticks <= rules.mid_ticks && rules.mid_ticks <= rules.far_ticks))
        throw std::invalid_argument("invalid interest rules");
    if ((observer_ && *observer_ != observer) || now < tick_)
        throw std::invalid_argument("reset subscriptions before changing observer or rewinding time");

    // 同一对象可能同时来自距离查询和优先名单。整轮校验通过后才改动订阅。
    std::unordered_map<EntityId, Candidate> retained;
    retained.reserve(candidates.size());
    for (const auto& row : candidates) {
        if (!row.id || !std::isfinite(row.distance) || row.distance < 0)
            throw std::invalid_argument("invalid interest candidate");
        const double radius = members_.contains(row.id) ? rules.leave_distance : rules.enter_distance;
        if (!row.priority && row.distance > radius) continue;
        auto [it, inserted] = retained.try_emplace(row.id, row);
        if (!inserted) {
            it->second.priority |= row.priority;
            it->second.distance = std::min(it->second.distance, row.distance);
        }
    }

    observer_ = observer;
    tick_ = now;
    Delta delta;
    for (const auto& [id, sub] : members_)
        if (!retained.contains(id)) delta.left.push_back(id);
    std::sort(delta.left.begin(), delta.left.end());
    for (auto id : delta.left) members_.erase(id);
    std::erase_if(waiting_since_, [&](const auto& entry) { return !retained.contains(entry.first); });

    std::vector<DueUpdate> due;
    for (const auto& [id, row] : retained) {
        const auto period = row.priority || row.distance <= rules.near_distance ? rules.near_ticks
                          : row.distance <= rules.mid_distance ? rules.mid_ticks : rules.far_ticks;
        auto it = members_.find(id);
        if (it == members_.end()) {
            const Tick since = waiting_since_.try_emplace(id, now).first->second;
            due.push_back({id, since, period, row.priority});
            continue;
        }
        auto& sub = it->second;
        sub.period = period;
        sub.priority = row.priority;
        if (id != observer && now - sub.last_update < period) continue;
        // 自身始终排首位。其他行已到期，相加不会超过当前刻度。
        const Tick deadline = id == observer ? now : sub.last_update + period;
        due.push_back({id, deadline, period, row.priority});
    }
    select_updates(due, rules.budget, rules.far_ticks, observer);
    for (const auto& row : due) {
        // 对齐周期起点，宿主每两步调用时，五步档交替间隔四步和六步。
        const Tick aligned = now - now % row.period;
        const Subscription sub{row.period, aligned, row.priority};
        if (members_.insert_or_assign(row.id, sub).second) {
            delta.entered.push_back(row.id);
            waiting_since_.erase(row.id);
        }
        delta.updates.push_back(row.id);
    }
    return delta;
}

void SubscriptionSet::reset() noexcept {
    observer_.reset();
    tick_ = 0;
    members_.clear();
    waiting_since_.clear();
}

} // namespace gamekit::interest
