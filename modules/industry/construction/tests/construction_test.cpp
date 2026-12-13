#include "gamekit/construction/construction.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::construction;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double max = std::numeric_limits<double>::max();
    Structure house;
    CHECK(house.validate_config({0.5}) && house.apply_config({0.5}));
    CHECK(!house.apply_config({-1}) && !house.apply_config({inf}));
    CHECK(!house.apply_config({std::numeric_limits<double>::quiet_NaN()}));
    CHECK(house.config().tolerance == 0.5);
    CHECK(!house.add_foundation(0, {}, {}));
    CHECK(!house.add_foundation(3, {inf, 0, 0}, {}));
    CHECK(!house.add_foundation(3, {max, 0, 0}, {{1, {max, 0, 0}}}));
    CHECK(house.capture().empty());
    CHECK(house.add_foundation(1, {max, 0, 0}, {{1, {}}}));
    CHECK(!house.snap({{1, 0, 1}}, {-max, 0, 0}));
    CHECK(!house.snap({{1, 0, 1, {-max, 0, 0}}}, {max, 0, 0}));
    CHECK(house.restore({}) && house.config().tolerance == 0.5);

    // 两个地基相距四米，梁的两个接头应推导出同一个梁中心。
    CHECK(house.add_foundation(3, {1, 0, 2}, {{7, {0, 2, 0}}, {8, {0, 0, 1}}}));
    CHECK(house.add_foundation(4, {5, 0, 2}, {{7, {0, 2, 0}}}));
    const Connection left{3, 0, 7, {-2, 0, 0}};
    const Connection right{4, 0, 7, {2, 0, 0}};
    const Position center{3, 2, 2};
    const Position proposed{3, 2, 2.5};
    const auto base = house.capture();
    CHECK(house.snap({left, right}, proposed) == center);
    CHECK(!house.snap({left, right}, {3.5, 2.5, 2}));
    CHECK(!house.snap({left}, {0, 0, std::numeric_limits<double>::quiet_NaN()}));
    CHECK(!house.connect(0, {left}, center));
    CHECK(!house.connect(3, {left}, center));
    CHECK(!house.connect(2, {}, center));
    CHECK(!house.connect(2, {left, {5, 0, 7}}, center));
    CHECK(!house.connect(2, {left, {3, 2, 7}}, center));
    CHECK(!house.connect(2, {left, {4, 0, 8, right.offset}}, center));
    CHECK(!house.connect(2, {left, {4, 0, 7, {2.1, 0, 0}}}, center));
    CHECK(!house.connect(2, {left, left}, center));
    CHECK(!house.connect(2, {left}, center, {{0, {}}}));
    CHECK(house.apply_config({0.49}) && !house.connect(2, {left, right}, proposed));
    CHECK(house.capture() == base);

    const std::vector<Connection> beam{left, right};
    CHECK(house.apply_config({0.5}) && house.connect(2, beam, proposed, {{9, {0, 1, 0}}}));
    CHECK(house.capture().at(2).position == center && house.supports(2) == beam);
    CHECK(house.supports(3).empty() && house.supports(42).empty());
    CHECK(!house.snap({left}, center) && !house.snap({right}, center));
    CHECK(!house.add_foundation(2, {}, {}));
    CHECK(!house.connect(42, {left}, center));
    CHECK(!house.preview_removal({}) && !house.preview_removal({3, 3}));
    CHECK(!house.preview_removal({3, 42}));

    // 预览后新增屋顶，旧方案不可连带拆除新构件。
    const auto stale = house.preview_removal({2});
    CHECK(stale && house.connect(1, {{2, 0, 9}}, {3, 3, 2}));
    const auto saved = house.capture();
    CHECK(!house.remove(*stale));
    const auto both = house.preview_removal({4, 3});
    CHECK((both == RemovalPlan{{3, 4}, {1, 2}, {}}));
    const auto one = house.preview_removal({3});
    CHECK((one == RemovalPlan{{3}, {}, {2}}));
    CHECK(!house.remove({{3}, {2}, {}}) && house.capture() == saved);
    CHECK(house.remove(*one) && !house.remove(*one));
    CHECK(house.supports(2) == std::vector<Connection>{right} && house.supports(1).size() == 1);
    CHECK(!house.snap({right}, center));
    const auto last = house.preview_removal({4});
    CHECK((last == RemovalPlan{{4}, {1, 2}, {}}));
    CHECK(house.remove(*last) && house.capture().empty());

    Structure copy;
    CHECK(copy.restore(saved) && copy.capture() == saved && copy.config().tolerance == 0);
    CHECK(copy.preview_removal({3, 4}) == both && copy.remove(*both) && copy.capture().empty());
    CHECK(house.restore(saved) && house.config().tolerance == 0.5);
    CHECK(!house.snap({left}, center) && !house.snap({right}, center));
    const auto take_beam = house.preview_removal({2, 1});
    CHECK((take_beam == RemovalPlan{{1, 2}, {}, {}}));
    CHECK(house.remove(*take_beam) && house.capture() == base && house.snap(beam, center));

    // 恢复时逐个复核支点，不能把丢失连接的子构件当作地基。
    auto invalid = saved;
    invalid.at(1).position.x += 0.1;
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.emplace(5, saved.at(2));
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.erase(3);
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.at(2).supports.clear();
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.at(2).foundation = true;
    CHECK(!house.restore(invalid));
    invalid = saved;
    invalid.at(1).sockets.push_back({7, {0, -1, 0}});
    invalid.at(2).supports = {{1, 0, 7}};
    CHECK(!house.restore(invalid));
    invalid.at(2).supports.push_back(left);
    CHECK(!house.restore(invalid));
    CHECK(house.capture() == base && house.snap(beam, center));

    // 同一父构件的多个插槽分别计数。间接失去一条支撑路径的构件仍可保留。
    Structure frame;
    CHECK(frame.add_foundation(1, {}, {{1, {}}, {1, {}}}));
    CHECK(frame.add_foundation(2, {}, {{1, {}}}));
    CHECK(frame.connect(3, {{1, 0, 1}, {1, 1, 1}}, {}, {{1, {}}}));
    CHECK(frame.connect(4, {{2, 0, 1}, {3, 0, 1}}, {}));
    CHECK(frame.restore(frame.capture()));
    const auto cascade = frame.preview_removal({1});
    CHECK((cascade == RemovalPlan{{1}, {3}, {4}}));
    CHECK(frame.remove(*cascade) && frame.supports(4).size() == 1);
    CHECK(frame.supports(4).front().parent == 2 && !frame.snap({{2, 0, 1}}, {}));

    // 0.1 + 0.2 与 0.3 有舍入差异。首个支点失效后，恢复不得移动梁或其子构件。
    Structure decimal;
    CHECK(decimal.add_foundation(1, {0.1, 0, 0}, {{1, {0.2, 0, 0}}}));
    CHECK(decimal.add_foundation(2, {0.3, 0, 0}, {{1, {}}}));
    CHECK(decimal.connect(3, {{1, 0, 1}, {2, 0, 1}}, {0.3, 0, 0}, {{1, {}}}));
    CHECK(decimal.connect(4, {{3, 0, 1}}, {0.3, 0, 0}));
    const auto remove_first = decimal.preview_removal({1});
    CHECK(remove_first && decimal.remove(*remove_first));
    const auto remaining = decimal.capture();
    CHECK(remaining.at(3).position.x == 0.1 + 0.2);
    CHECK(decimal.restore(remaining) && decimal.capture() == remaining);
    auto misaligned = remaining;
    misaligned.at(2).position.x += 1e-11;
    CHECK(decimal.apply_config({1}) && !decimal.restore(misaligned));
    CHECK(decimal.capture() == remaining && !decimal.snap({{2, 0, 1}}, {0.3, 0, 0}));
}
