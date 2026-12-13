#include "gamekit/interest/interest.hpp"

#include <limits>
#include <stdexcept>

using namespace gamekit::interest;

namespace {
constexpr Rules rules{10, 20, 30, 35, 2, 5, 10, 8};
using Ids = std::vector<EntityId>;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class F>
void rejects(F operation) {
    try {
        operation();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("expected invalid_argument");
}

void boundaries() {
    SubscriptionSet view;
    Candidate rows[]{{4, 35}, {3, 30}, {2, 20}, {1, 10}, {2, 22}};
    auto delta = view.select(rules, 0, 2, rows);
    const auto& members = view.members();
    check(delta.entered == Ids{1, 2, 3} && delta.entered == delta.updates, "baseline");
    check(members.at(1).period == 2 && members.at(2).period == 5 &&
          members.at(3).period == 10, "inclusive tiers");
    rows[1].distance = 35;
    delta = view.select(rules, 0, 4, rows);
    check(delta.left.empty() && delta.updates == Ids{1} && !members.contains(4), "retention");
    rows[1].distance = 35.1;
    delta = view.select(rules, 0, 6, rows);
    check(delta.left == Ids{3} && members.at(2).last_update == 5, "aligned deadline");
    rows[1].distance = 32;
    check(view.select(rules, 0, 8, rows).entered.empty(), "hysteresis");
    rows[1].distance = 30;
    delta = view.select(rules, 0, 10, rows);
    check(delta.entered == Ids{3} && delta.updates == Ids{1, 2, 3}, "reentry");
    check(view.select(rules, 0, 11, {}).left == Ids{1, 2, 3} && members.empty(), "missing");
}

void priority_and_budget() {
    SubscriptionSet view;
    auto limited = rules;
    limited.budget = 2;
    Candidate rows[]{{1, 0}, {2, 3}, {3, 100, true}, {3, 90}, {4, 6}};
    auto delta = view.select(limited, 1, 2, rows);
    check(delta.updates == Ids{1, 3} && view.members().size() == 2 &&
          view.members().at(3).priority, "priority across range");
    // 持续优先对象仍需让位于等待足够久的普通对象。
    for (Tick tick = 4; tick <= 20; tick += 2) {
        delta = view.select(limited, 1, tick, rows);
        check(delta.updates.size() == 2 && delta.updates.front() == 1, "per-view budget");
    }
    check(view.members().size() == 4, "waiting candidates eventually enter");
    rows[2].priority = false;
    limited.budget = 0;
    delta = view.select(limited, 1, 22, rows);
    check(delta.updates.empty() && delta.left == Ids{3}, "removal outside budget");
    view.reset();
    check(view.select(limited, 0, 1, rows).entered.empty(), "zero budget");
    check(view.select(limited, 0, 2, {}).left.empty(), "cancel unserved candidates");

    std::vector<DueUpdate> due{{5, 12, 3, false}, {4, 12, 2, false},
                               {3, 12, 2, false}, {2, 22, 2, true}, {1, 11, 4, false}};
    select_updates(due, 4, 10);
    check(due.size() == 4 && due[0].id == 1 && due[1].id == 2 &&
          due[2].id == 3 && due[3].id == 4, "deadline, priority, period, id");
}

void rule_changes() {
    SubscriptionSet view;
    const Candidate rows[]{{1, 15}, {2, 20}};
    auto initial = rules;
    initial.budget = 1;
    check(view.select(initial, 0, 10, rows).entered == Ids{1}, "initial budget");

    auto changed = initial;
    changed.near_distance = 15;
    changed.budget = 2;
    changed.near_ticks = changed.mid_ticks + 1;
    rejects([&] { (void)view.select(changed, 0, 100, {}); });
    check(view.members().size() == 1 && view.members().at(1).period == initial.mid_ticks &&
          view.members().at(1).last_update == 10, "invalid rules preserve subscription");

    // 对象 2 从第 10 刻开始等待，对象 1 按新近档周期在第 11 刻到期。
    changed.near_ticks = 1;
    const auto delta = view.select(changed, 0, 11, rows);
    check(delta.updates == Ids{2, 1} && delta.entered == Ids{2} && delta.left.empty() &&
          view.members().at(1).period == 1 && view.members().at(1).last_update == 11,
          "new tiers and budget preserve waiting order");
}

void isolation_and_validation() {
    SubscriptionSet first, second;
    auto limited = rules;
    limited.budget = 1;
    Candidate rows[]{{2, 0}, {3, 0}};
    check(first.select(limited, 0, 10, rows).entered == Ids{2}, "first view");
    check(second.select(limited, 3, 1, rows).entered == Ids{3}, "second view");
    rejects([&] { (void)first.select(rules, 0, 9, rows); });
    rejects([&] { (void)first.select(rules, 1, 11, rows); });
    auto bad = rules;
    bad.near_ticks = 0;
    rejects([&] { (void)first.select(bad, 0, 11, {}); });
    bad = rules;
    bad.enter_distance = 36;
    rejects([&] { (void)first.select(bad, 0, 11, {}); });
    bad.leave_distance = std::numeric_limits<double>::infinity();
    rejects([&] { (void)first.select(bad, 0, 11, {}); });
    for (auto invalid : {Candidate{0, 1}, Candidate{1, -1}, Candidate{1, std::numeric_limits<double>::quiet_NaN()}}) {
        Candidate mixed[]{{1, 2}, invalid};
        rejects([&] { (void)first.select(limited, 0, 100, mixed); });
    }
    Candidate next[]{{1, 0}, {2, 0}, {3, 0}};
    check(first.members().size() == 1 && first.members().contains(2) &&
          first.select(limited, 0, 11, next).entered == Ids{3}, "failure preserves waiting order");
    first.reset();
    check(first.members().empty() && second.members().contains(3), "isolated reset");
    constexpr auto end = std::numeric_limits<Tick>::max();
    check(first.select(rules, 2, end, rows).updates == Ids{2, 3}, "large clock");
    check(first.select(rules, 2, end, rows).updates == Ids{2}, "no deadline wrap");
}
}

int main() {
    boundaries();
    priority_and_budget();
    rule_changes();
    isolation_and_validation();
}
