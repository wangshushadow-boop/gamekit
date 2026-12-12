#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace gamekit::interest {

using EntityId = std::uint64_t;
using Tick = std::uint64_t;

struct Rules {
    double near_distance, mid_distance, enter_distance, leave_distance;
    std::uint32_t near_ticks, mid_ticks, far_ticks;
    std::size_t budget;
};

struct Candidate {
    EntityId id;
    double distance;
    bool priority = false;
};

struct Subscription {
    std::uint32_t period;
    Tick last_update;
    bool priority;
};

struct Delta {
    std::vector<EntityId> entered, left, updates;
};

struct DueUpdate {
    EntityId id;
    Tick deadline;
    std::uint32_t period;
    bool priority;
};

// 宿主可用同一规则为其他通道排序，调用后仅保留预算内的到期行。
void select_updates(std::vector<DueUpdate>& due, std::size_t budget, Tick priority_bonus,
                    EntityId observer = 0);

class SubscriptionSet {
public:
    // 每次提供完整候选。观察者编号 0 表示没有自身行。
    [[nodiscard]] Delta select(const Rules& rules, EntityId observer, Tick now,
                               std::span<const Candidate> candidates);
    [[nodiscard]] const std::unordered_map<EntityId, Subscription>& members() const noexcept {
        return members_;
    }
    void reset() noexcept;

private:
    std::optional<EntityId> observer_;
    Tick tick_ = 0;
    std::unordered_map<EntityId, Subscription> members_;
    std::unordered_map<EntityId, Tick> waiting_since_;
};

} // namespace gamekit::interest
