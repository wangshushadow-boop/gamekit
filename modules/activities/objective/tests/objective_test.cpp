#include "gamekit/objective/objective.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::objective;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    try { Counter invalid(0); return 1; } catch (const std::invalid_argument&) {}
    try { Discovery invalid(0); return 1; } catch (const std::invalid_argument&) {}

    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    Counter count(maximum);
    CHECK(!count.complete() && count.current() == 0 && count.target() == maximum);
    CHECK(count.add(0) == Update::unchanged);
    CHECK(count.add(maximum - 1) == Update::advanced);
    const auto partial = count.capture();
    CHECK(count.add(maximum) == Update::completed && count.current() == maximum);
    CHECK(count.add() == Update::unchanged && count.complete());
    CHECK(count.restore(partial) && !count.complete());
    CHECK(count.add() == Update::completed);
    Counter other(3);
    CHECK(other.add() == Update::advanced);
    CHECK(!other.restore(partial) && !other.restore({4, 3}) && other.current() == 1);
    CHECK(other.restore({3, 3}) && other.complete() && other.add() == Update::unchanged);

    Counter visits(5);
    CHECK(!visits.apply_config({0}) && visits.add(2) == Update::advanced);
    const auto progress = visits.capture();
    auto goal = visits.config();
    goal.target = 3;
    CHECK(visits.validate_config(goal) && visits.capture() == progress);
    CHECK(!visits.validate_config({1}) && !visits.apply_config({1}));
    CHECK(!visits.apply_config({2}) && visits.capture() == progress);
    CHECK(visits.apply_config(goal) && visits.current() == 2 && visits.target() == 3);
    CHECK(!visits.restore(progress) && visits.add() == Update::completed);
    CHECK(!visits.apply_config({4}) && visits.apply_config(goal) && visits.add() == Update::unchanged);

    constexpr auto high = std::uint64_t{1} << 63;
    Discovery first(high | 5), second(high | 5);
    CHECK(first.target() == 3 && first.current() == 0 && first.contains(0));
    CHECK(first.discover(0) == Update::invalid && first.discover(2) == Update::invalid);
    CHECK(first.discover(5) == Update::invalid && first.current() == 0);
    CHECK(first.discover(high) == Update::advanced && first.contains(high));
    CHECK(first.discover(high) == Update::unchanged && first.current() == 1);
    CHECK(first.discover(4) == Update::advanced && !first.contains(5));
    const auto saved = first.capture();
    CHECK(second.current() == 0 && second.restore(saved));
    CHECK(second.contains(high | 4) && second.current() == 2);
    CHECK(first.discover(1) == Update::completed && first.complete());
    CHECK(first.discover(4) == Update::unchanged && first.discover(2) == Update::invalid);
    CHECK(!second.complete() && !second.restore({2, high | 5}));
    CHECK(!second.restore({1, 5}) && second.capture() == saved);
    CHECK(second.restore(first.capture()) && second.complete());
    CHECK(first.restore(saved) && first.discover(1) == Update::completed);

    Discovery places(high | 1);
    CHECK(!places.apply_config({0}) && places.discover(high) == Update::advanced);
    const auto known = places.capture();
    auto rules = places.config();
    rules.required = high | 2;
    CHECK(places.validate_config(rules) && places.capture() == known);
    CHECK(!places.validate_config({2}) && !places.apply_config({2}));
    CHECK(!places.apply_config({high}) && places.capture() == known);
    CHECK(places.apply_config(rules) && places.contains(high) && !places.restore(known));
    CHECK(places.discover(1) == Update::invalid && places.discover(2) == Update::completed);
    CHECK(!places.apply_config({high | 3}) && places.apply_config(rules) && places.complete());
}
