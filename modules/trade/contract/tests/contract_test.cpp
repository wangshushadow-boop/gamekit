#include "gamekit/contract/contract.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::contract;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

static bool invalid(Terms terms) {
    try {
        Contract contract(terms);
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

int main() {
    CHECK(invalid({0, 1, 2, 5, 3, 8}));
    CHECK(invalid({1, 0, 2, 5, 3, 8}));
    CHECK(invalid({1, 1, 0, 5, 3, 8}));
    CHECK(invalid({1, 1, 1, 5, 3, 8}));
    CHECK(invalid({1, 1, 2, 0, 3, 8}));
    CHECK(invalid({1, 1, 2, 5, 8, 8}));
    CHECK(invalid({1, 1, 2, 5, 9, 8}));

    constexpr Terms terms{1, 1, 2, 5, 3, 8};
    Contract order(terms);
    CHECK(order.status() == Status::active && order.delivered() == 0);
    CHECK(order.deliver(2, 11, 2) == DeliveryResult::accepted);
    const auto partial = order.capture();
    CHECK(order.advance(2) == AdvanceResult::rejected);
    CHECK(order.deliver(1, 11, 2) == DeliveryResult::rejected);
    CHECK(order.deliver(1, 12, 3) == DeliveryResult::rejected);
    CHECK(order.deliver(2, 0, 3) == DeliveryResult::rejected);
    CHECK(order.deliver(2, 12, 0) == DeliveryResult::rejected);
    CHECK(order.deliver(2, 12, 4) == DeliveryResult::rejected);
    CHECK(order.deliver(2, 11, 2) == DeliveryResult::duplicate);
    CHECK(order.deliver(2, 11, 3) == DeliveryResult::rejected);
    CHECK(order.capture() == partial && order.delivered() == 2);
    CHECK(order.advance(7) == AdvanceResult::accepted);
    CHECK(order.deliver(2, 12, 3) == DeliveryResult::fulfilled);
    CHECK(order.deliver(2, 12, 3) == DeliveryResult::duplicate);
    CHECK(order.deliver(2, 13, 1) == DeliveryResult::rejected);
    CHECK(order.advance(8) == AdvanceResult::accepted);
    CHECK(order.status() == Status::fulfilled && order.delivered() == 5);

    Contract late(terms);
    CHECK(late.restore(partial) && late.capture() == partial);
    CHECK(late.deliver(2, 11, 2) == DeliveryResult::duplicate);
    CHECK(late.advance(7) == AdvanceResult::accepted && late.status() == Status::active);
    CHECK(late.advance(8) == AdvanceResult::breached && late.status() == Status::breached);
    CHECK(late.advance(8) == AdvanceResult::accepted);
    CHECK(late.advance(7) == AdvanceResult::rejected);
    CHECK(late.deliver(2, 12, 3) == DeliveryResult::rejected);
    CHECK(late.deliver(2, 11, 2) == DeliveryResult::duplicate);
    CHECK(late.delivered() == 2 && order.delivered() == 5);
    Contract restored(terms);
    CHECK(restored.restore(late.capture()) && restored.status() == Status::breached);
    CHECK(restored.advance(20) == AdvanceResult::accepted);
    CHECK(restored.restore(order.capture()) && restored.status() == Status::fulfilled);
    CHECK(restored.deliver(2, 12, 3) == DeliveryResult::duplicate);
    CHECK(restored.restore(partial) && restored.advance(20) == AdvanceResult::breached);

    Contract amended(terms);
    CHECK(amended.restore(partial) && amended.advance(6) == AdvanceResult::accepted);
    auto expected = amended.capture();
    const auto rejects_change = [&](ContractConfig change) {
        return !amended.validate_config(change) && !amended.apply_config(change) &&
               amended.capture() == expected && amended.delivered() == 2;
    };
    CHECK(rejects_change({1, 10}));
    CHECK(rejects_change({2, 10}));
    CHECK(rejects_change({4, 6}));
    auto change = amended.config();
    change.required = 4;
    change.due_at = 10;
    CHECK(amended.validate_config(change) && amended.capture() == expected);
    CHECK(amended.apply_config(change) && amended.config() == change);
    expected.terms.required = 4;
    expected.terms.due_at = 10;
    CHECK(amended.capture() == expected && amended.delivered() == 2);
    CHECK(!amended.restore(partial) && amended.restore(expected));
    CHECK(amended.advance(8) == AdvanceResult::accepted);
    CHECK(amended.deliver(2, 11, 2) == DeliveryResult::duplicate);
    CHECK(amended.deliver(2, 12, 3) == DeliveryResult::rejected);
    CHECK(amended.deliver(2, 12, 2) == DeliveryResult::fulfilled);
    CHECK(amended.apply_config(change));
    CHECK(!amended.apply_config({6, 12}) && amended.status() == Status::fulfilled);
    CHECK(!late.apply_config({6, 12}) && late.status() == Status::breached);

    const auto before = order.capture();
    const auto rejects = [&](const ContractSnapshot& bad) {
        return !order.restore(bad) && order.capture() == before && order.delivered() == 5;
    };
    CHECK(rejects({{2, 1, 2, 5, 3, 8}, 3, {}}));
    CHECK(rejects({{1, 1, 2, 6, 3, 8}, 3, {}}));
    CHECK(rejects({terms, 2, {}}));
    CHECK(rejects({terms, 3, {{0, {1, 3}}}}));
    CHECK(rejects({terms, 3, {{1, {0, 3}}}}));
    CHECK(rejects({terms, 3, {{1, {1, 2}}}}));
    CHECK(rejects({terms, 3, {{1, {1, 4}}}}));
    CHECK(rejects({terms, 8, {{1, {1, 8}}}}));
    CHECK(rejects({terms, 3, {{1, {3, 3}}, {2, {3, 3}}}}));

    constexpr auto limit = std::numeric_limits<std::uint64_t>::max();
    Contract large({2, 1, 2, limit, 0, limit});
    CHECK(large.deliver(2, 1, limit - 1) == DeliveryResult::accepted);
    auto overflow = large.capture();
    overflow.receipts.emplace(2, Receipt{2, 0});
    CHECK(!large.restore(overflow) && large.delivered() == limit - 1);
    CHECK(large.deliver(2, 2, 2) == DeliveryResult::rejected);
    CHECK(large.deliver(2, 2, 1) == DeliveryResult::fulfilled);
    CHECK(large.advance(limit) == AdvanceResult::accepted && large.delivered() == limit);
}
