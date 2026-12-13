#include "gamekit/objective/contribution.hpp"
#include "gamekit/objective/objective.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::objective;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    using enum ContributionResult;
    try { ContributionLedger bad(0, 2); return 1; } catch (const std::invalid_argument&) {}
    try { ContributionLedger bad(7, 0); return 1; } catch (const std::invalid_argument&) {}
    ContributionLedger ledger(7, 2);
    Counter stage(5);
    constexpr Contribution first{7, 2, 10, 1, 41, 6};
    CHECK(ledger.total(10, 1) == 0);
    CHECK(ledger.record(first) == recorded);
    CHECK(stage.add(first.amount) == Update::completed);
    CHECK(ledger.record({7, 2, 10, 1, 42, 3}) == recorded);
    CHECK(stage.add(3) == Update::unchanged && stage.current() == 5);
    CHECK(ledger.total(10, 1) == 9);

    // 同一事实可同时属于多名参与者、不同贡献类型。
    CHECK(ledger.record({7, 2, 11, 1, 41, 4}) == recorded);
    CHECK(ledger.record({7, 2, 10, 2, 41, 5}) == recorded);
    CHECK(ledger.total(11, 1) == 4 && ledger.total(10, 2) == 5);
    const auto saved = ledger.capture();
    CHECK(ledger.record(first) == duplicate);
    CHECK(ledger.record({7, 2, 10, 1, 41, 7}) == conflict);
    CHECK(ledger.record({8, 2, 10, 1, 41, 6}) == wrong_source);
    CHECK(ledger.record({7, 1, 10, 1, 41, 6}) == wrong_round);
    CHECK(ledger.record({7, 3, 10, 1, 41, 6}) == wrong_round);
    CHECK(ledger.record({7, 2, 0, 1, 41, 6}) == invalid);
    CHECK(ledger.record({7, 2, 10, 0, 41, 6}) == invalid);
    CHECK(ledger.record({7, 2, 10, 1, 0, 6}) == invalid);
    CHECK(ledger.record({7, 2, 10, 1, 41, 0}) == invalid);
    CHECK(ledger.capture() == saved);

    ContributionLedger next(7, 3), other(8, 2);
    CHECK(!next.restore(saved) && !other.restore(saved));
    CHECK(next.record(first) == wrong_round);
    CHECK(next.record({7, 3, 10, 1, 41, 6}) == recorded);
    CHECK(other.record({8, 2, 10, 1, 41, 6}) == recorded);
    CHECK(next.total(10, 1) == 6 && ledger.total(10, 1) == 9);

    ContributionLedger loaded(7, 2);
    CHECK(loaded.restore(saved) && loaded.capture() == saved);
    CHECK(loaded.record(first) == duplicate && loaded.total(10, 1) == 9);
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    CHECK(loaded.record({7, 2, 10, 1, 43, maximum}) == overflow);
    CHECK(loaded.capture() == saved);
    CHECK(loaded.record({7, 2, 10, 1, 43, maximum - 9}) == recorded);
    CHECK(loaded.record(first) == duplicate && loaded.total(10, 1) == maximum);
    CHECK(loaded.record({7, 2, 10, 2, 43, 1}) == recorded);

    // 拒绝损坏的快照，保留读档后新写入的全部事实。
    const auto before = loaded.capture();
    for (Contribution extra : {first, Contribution{7, 2, 10, 1, 41, 7},
                               Contribution{7, 1, 10, 1, 44, 1}, Contribution{8, 2, 10, 1, 44, 1},
                               Contribution{7, 2, 10, 1, 44, 0}, Contribution{7, 2, 10, 1, 44, maximum}}) {
        auto corrupt = saved;
        corrupt.facts.push_back(extra);
        CHECK(!loaded.restore(corrupt) && loaded.capture() == before);
        CHECK(loaded.total(10, 1) == maximum);
    }
    CHECK(loaded.restore(saved) && loaded.total(10, 1) == 9);
}
