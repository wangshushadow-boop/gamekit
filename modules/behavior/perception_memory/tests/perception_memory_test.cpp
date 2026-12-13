#include "gamekit/perception_memory/perception_memory.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::perception_memory;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

struct Position { int x, y; };

int main() {
    Memory<Position> a, b, c;
    CHECK(!a.target() && !a.lose(0) && !a.observe(0, {}, 0));
    CHECK(a.observe(1, {2, 3}, 0) && a.lose(0));
    CHECK(a.lost_since() == 0 && !a.lose(1) && a.lost_since() == 0);
    CHECK(b.observe(1, {4, 5}, 0) && !a.receive(b, 1));
    CHECK(b.observe(2, {4, 5}, 1) && !a.receive(b, 1));
    CHECK(b.observe(1, {4, 5}, 2) && !a.receive(b, 1));
    CHECK(a.clue().x == 2 && a.observed_at() == 0);
    CHECK(a.can_receive(b, 2) && a.receive(b, 2) && !a.receive(b, 2));
    CHECK(a.clue().x == 4 && a.observed_at() == 2 && a.lost_since() == 0);
    CHECK(c.observe(1, {1, 1}, 0) && c.lose(1) && !c.receive(a, 2));
    CHECK(!c.receive(b, 0) && !c.observe(1, {}, 0));
    CHECK(b.observe(1, {6, 7}, 3) && a.receive(b, 3, false));
    CHECK(a.observed_at() == 3 && a.clue().x == 4 && a.lost_since() == 0);
    CHECK(!a.observe(0, {}, 4) && !a.observe(2, {}, 2) && !a.forget_if_expired(2, 0, 1));
    CHECK(!a.forget_if_expired(4, .5, .1) && a.forget_if_expired(5, .5, .1));
    CHECK(!a.target() && !a.lost_since() && b.target() == 1 && c.clue().x == 1);

    CHECK(!b.lose(2) && b.lose(4) && !b.observe(1, {}, 3));
    CHECK(b.observe(1, {8, 9}, 4) && !b.lost_since() && b.clue().y == 9);
    CHECK(!b.forget_if_expired(10, 0, 1));
    CHECK(b.observe(2, {}, 10) && b.target() == 2 && b.lose(10));
    CHECK(b.forget_if_expired(10, 0, 1) && !b.target());

    constexpr auto inf = std::numeric_limits<double>::infinity();
    constexpr auto nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(!c.forget_if_expired(5, -1, 1) && !c.forget_if_expired(5, nan, 1));
    CHECK(!c.forget_if_expired(5, 0, 0) && !c.forget_if_expired(5, 0, inf));
    CHECK(c.target() == 1 && c.lost_since() == 1 && c.observed_at() == 0);
    constexpr Tick last = std::numeric_limits<Tick>::max();
    CHECK(c.observe(1, {}, last - 1) && c.lose(last - 1));
    CHECK(!c.forget_if_expired(last, 2, 1) && c.forget_if_expired(last, 1, 1));
}
