#include "gamekit/market/market.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::market;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr auto max_price = std::numeric_limits<std::int64_t>::max();
    constexpr auto max_id = std::numeric_limits<OrderId>::max();
    OrderBook book;
    CHECK(!book.place(0, Side::buy, 5, 1));
    CHECK(!book.place(1, static_cast<Side>(2), 5, 1));
    CHECK(!book.place(1, Side::sell, -1, 1) && !book.place(1, Side::sell, 0, 1));
    CHECK(!book.place(1, Side::buy, 5, -1) && !book.place(1, Side::buy, 5, 0));
    CHECK(!book.place(1, Side::buy, max_price, 2));
    CHECK(book.capture() == MarketSnapshot{});

    int calls = 0;
    Trade trade{};
    const auto accept = [&](const Trade& t) { ++calls; trade = t; return true; };
    CHECK(book.match(accept) == MatchResult::no_match);
    CHECK(book.place(1, Side::sell, 12, 5) == 1);
    CHECK(book.match(accept) == MatchResult::no_match);
    CHECK(book.place(2, Side::buy, 10, 4) == 2);
    CHECK(book.match(accept) == MatchResult::no_match && calls == 0);
    CHECK(!book.place(1, Side::buy, 12, 1) && !book.place(2, Side::sell, 9, 1));
    CHECK(book.place(3, Side::sell, 10, 3) == 3);
    CHECK(book.place(4, Side::sell, 10, 3) == 4);
    CHECK(book.place(5, Side::buy, 11, 1) == 5);
    const auto pending = book.capture();
    CHECK(book.match({}) == MatchResult::rejected);
    bool guarded = false;
    CHECK(book.match([&](const Trade& t) {
        guarded = t == Trade{5, 3, 5, 3, 10, 1} && book.capture() == pending
            && !book.cancel(3, 3) && !book.place(2, Side::buy, 11, 5)
            && !book.restore({}) && book.match(accept) == MatchResult::rejected;
        return false;
    }) == MatchResult::rejected);
    CHECK(guarded && book.capture() == pending && calls == 0);
    try {
        (void)book.match([](const Trade&) -> bool { throw 42; });
        CHECK(false);
    } catch (int e) {
        CHECK(e == 42 && book.capture() == pending);
    }
    CHECK(book.match(accept) == MatchResult::filled && calls == 1);
    CHECK((trade == Trade{5, 3, 5, 3, 10, 1}));
    CHECK(!book.order(5) && !book.cancel(5, 5) && book.order(3)->remaining == 2);

    OrderBook other;
    const auto partial = book.capture();
    CHECK(other.restore(partial) && other.capture() == partial);
    CHECK(other.match(accept) == MatchResult::filled && (trade == Trade{2, 3, 2, 3, 10, 2}));
    CHECK(other.match(accept) == MatchResult::filled && (trade == Trade{2, 4, 2, 4, 10, 2}));
    CHECK(!other.cancel(4, 2) && other.cancel(4, 4) == 1 && !other.cancel(4, 4));
    CHECK(!other.order(2) && !other.order(3) && !other.order(4));
    CHECK(other.place(6, Side::buy, 15, 10) == 6);
    CHECK(other.place(7, Side::buy, 15, 10) == 7);
    CHECK(other.match(accept) == MatchResult::filled && (trade == Trade{6, 1, 6, 1, 12, 5}));
    CHECK(other.place(8, Side::sell, 10, 3) == 8);
    CHECK(other.match(accept) == MatchResult::filled && (trade == Trade{6, 8, 6, 8, 15, 3}));
    CHECK(other.cancel(6, 6) == 2 && other.cancel(7, 7) == 10);
    CHECK(book.capture() == partial);

    const auto rejects = [&](const MarketSnapshot& invalid) {
        return !book.restore(invalid) && book.capture() == partial;
    };
    const Order ask{1, 1, Side::sell, 9, 2};
    CHECK(rejects({0, {ask}}) && rejects({1, {ask, ask}}));
    CHECK(rejects({2, {{2, 2, Side::buy, 8, 1}, ask}}));
    CHECK(rejects({1, {{0, 1, Side::buy, 9, 1}}}));
    CHECK(rejects({1, {{1, 0, Side::buy, 9, 1}}}));
    CHECK(rejects({1, {{1, 1, static_cast<Side>(2), 9, 1}}}));
    CHECK(rejects({1, {{1, 1, Side::buy, 9, 0}}}));
    CHECK(rejects({1, {{1, 1, Side::buy, max_price, 2}}}));
    CHECK(rejects({2, {ask, {2, 1, Side::buy, 9, 1}}}));
    CHECK(book.restore({max_id - 1, {}}));
    CHECK(book.place(1, Side::buy, max_price, 1) == max_id);
    CHECK(!book.place(2, Side::sell, 1, 1) && book.cancel(max_id, 1) == 1);
    CHECK(book.restore({}) && book.capture() == MarketSnapshot{});
    CHECK(book.place(1, Side::sell, 1, max_price) == 1);
    CHECK(book.cancel(1, 1) == max_price);
}
