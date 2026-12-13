#include "gamekit/construction/construction.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::construction;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double max = std::numeric_limits<double>::max();
    Structure house;
    CHECK(!house.add_foundation(0, {}, {}));
    CHECK(!house.add_foundation(3, {inf, 0, 0}, {}));
    CHECK(!house.add_foundation(3, {max, 0, 0}, {{1, {max, 0, 0}}}));
    CHECK(house.capture().empty());
    CHECK(house.add_foundation(1, {max, 0, 0}, {{1, {}}}));
    CHECK(!house.snap({1, 0, 1}, {-max, 0, 0}, max) && house.remove(1));
    CHECK(house.add_foundation(3, {1, 0, 2}, {{7, {0, 2, 0}}, {8, {0, 0, 1}}}));
    const Connection wall{3, 0, 7};
    const Position joint{1, 2, 2};
    const Position near_joint{1, 2, 2.5};
    const auto base = house.capture();
    CHECK(house.snap(wall, near_joint, 0.5) == joint);
    CHECK(!house.snap(wall, {1.5, 2.5, 2}, 0.5));
    CHECK(!house.snap(wall, joint, -1) && !house.snap(wall, joint, inf));
    CHECK(!house.snap(wall, {0, 0, std::numeric_limits<double>::quiet_NaN()}, 1));
    CHECK(!house.connect(0, wall, joint, 0));
    CHECK(!house.connect(3, wall, joint, 0));
    CHECK(!house.connect(2, {5, 0, 7}, joint, 0));
    CHECK(!house.connect(2, {3, 2, 7}, joint, 0));
    CHECK(!house.connect(2, {3, 0, 8}, joint, 0));
    CHECK(!house.connect(2, wall, near_joint, 0.49));
    CHECK(!house.connect(2, wall, joint, 0, {{0, {}}}));
    CHECK(house.capture() == base);
    CHECK(house.connect(2, wall, near_joint, 0.5, {{9, {0, 1, 0}}}));
    CHECK(house.capture().at(2).position == joint && house.support(2) == wall);
    CHECK(!house.support(3) && !house.support(42));

    // 预览后收紧容差，提交须重新判断，失败时保留墙体支撑和空插槽。
    const auto with_wall = house.capture();
    const Connection roof{2, 0, 9};
    const Position near_roof{1, 3, 2.25};
    CHECK(house.snap(roof, near_roof, 0.25));
    CHECK(!house.connect(1, roof, near_roof, 0.1));
    CHECK(!house.connect(1, roof, near_roof, inf));
    CHECK(house.capture() == with_wall);
    CHECK(house.connect(1, roof, near_roof, 0.25));
    CHECK(house.support(1) == roof && house.support(2) == wall);
    const auto saved = house.capture();
    CHECK(!house.add_foundation(1, {}, {}));
    CHECK(!house.connect(4, wall, joint, 0));
    CHECK(!house.remove(2) && !house.remove(3) && !house.remove(42));
    CHECK(house.capture() == saved);

    Structure copy;
    CHECK(copy.restore(saved) && copy.capture() == saved);
    CHECK(!copy.snap(wall, joint, 0) && !copy.remove(2));
    CHECK(copy.remove(1) && !copy.remove(1) && copy.remove(2));
    CHECK(copy.connect(4, wall, joint, 0));
    CHECK(house.capture() == saved);

    auto invalid = saved;
    invalid.at(1).position.x += 1;
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.emplace(4, saved.at(2));
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.erase(3);
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.at(1).sockets.push_back({8, {0, -3, 0}});
    invalid.at(3).support = Connection{1, 0, 8};
    CHECK(!house.restore(invalid));
    CHECK(house.capture() == saved && !house.remove(2));
    CHECK(house.restore(base) && house.remove(3) && house.capture().empty());
}
