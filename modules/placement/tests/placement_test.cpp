#include "gamekit/placement/placement.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>

using namespace gamekit::placement;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr auto inf = std::numeric_limits<double>::infinity();
    constexpr auto largest = std::numeric_limits<double>::max();
    constexpr auto nan_value = std::numeric_limits<double>::quiet_NaN();
    constexpr double quarter_turn = std::numbers::pi / 2;
    CHECK(check_circles({1}, {.5}, 1.5) == Error::none);
    CHECK(check_circles({1}, {.5}, std::nextafter(1.5, 0)) == Error::overlap);
    CHECK(check_circles({1}, {.5}, 1.5, .25) == Error::insufficient_clearance);
    CHECK(check_circles({1}, {.5}, 1.75, .25) == Error::none);
    CHECK(check_circles({1}, {.5}, -1) == Error::invalid_input);
    CHECK(check_circles({0}, {.5}, 1) == Error::invalid_input);
    CHECK(check_circles({1}, {inf}, 1) == Error::invalid_input);
    CHECK(check_circles({1}, {.5}, nan_value) == Error::invalid_input);
    CHECK(check_circles({largest}, {largest}, 1) == Error::invalid_input);
    CHECK(check_circles({1}, {.5}, 2, -.1) == Error::invalid_input);

    const Footprint disk{{0, 0}, Circle{1}};
    const Footprint horizontal{{0, 0}, Rectangle{2, .5}};
    const Footprint vertical{{0, 0}, Rectangle{2, .5, quarter_turn}};
    CHECK(check_placement(disk, {}));
    CHECK(check_placement(disk, {}, false).error == Error::unsuitable_terrain);
    CHECK(check_placement({{inf, 1}, Circle{1}}, {}).error == Error::invalid_input);
    CHECK(check_placement({{largest, 1}, Circle{1}}, {}).error == Error::invalid_input);
    CHECK(check_placement({{}, Rectangle{1, -1}}, {}).error == Error::invalid_input);
    CHECK(check_placement({{}, Rectangle{1, 1, nan_value}}, {}).error == Error::invalid_input);

    std::array obstacles{
        Obstacle{{{2, 0}, Circle{1}}},
        Obstacle{{{0, 1.25}, Rectangle{1, .5}}, .25},
        Obstacle{{{0, 0}, Circle{0}}}
    };
    auto result = check_placement(disk, obstacles);
    CHECK(result.error == Error::overlap && result.obstacle_index == 1);
    obstacles[0].clearance = .1;
    result = check_placement(disk, obstacles);
    CHECK(result.error == Error::insufficient_clearance && result.obstacle_index == 0);
    result = check_placement(horizontal, std::span{obstacles}.subspan(1));
    CHECK(result.error == Error::invalid_input && result.obstacle_index == 1);
    CHECK(check_placement(disk, obstacles, false).obstacle_index == std::dynamic_extent);

    auto check_pair = [](Footprint a, Footprint b, double clearance = 0.) {
        const Obstacle obstacle{b, clearance};
        return check_placement(a, {&obstacle, 1}).error;
    };
    const Footprint right{{1.5, 0}, Circle{1}};
    CHECK(check_pair(horizontal, right) == Error::overlap);
    CHECK(check_pair(right, vertical) == Error::none);
    CHECK(check_pair(vertical, right, .01) == Error::insufficient_clearance);
    CHECK(check_pair(horizontal, vertical) == Error::overlap); // 交叉但互不包含顶点。
    CHECK(check_pair(horizontal, horizontal) == Error::overlap);
    CHECK(check_pair(horizontal, {{2.5, 0}, Rectangle{2, .5, -quarter_turn}}) == Error::none);

    // 两轴投影的空隙分别为 3、4，最短边界距离为 5。
    const Footprint box{{0, 0}, Rectangle{1, 1}};
    const Footprint diagonal{{5, 6}, Rectangle{1, 1}};
    CHECK(check_pair(box, diagonal, 5) == Error::none);
    CHECK(check_pair(diagonal, box, 5.01) == Error::insufficient_clearance);
    CHECK(check_pair(box, {{4, 5}, Circle{5}}) == Error::none);
    CHECK(check_pair(box, {{4, 5}, Circle{5.01}}) == Error::overlap);

    // 只有斜放矩形自身的轴能分离两者，交换输入后结果相同。
    const Footprint tilted{{1.5, 1.5}, Rectangle{2, .5, -quarter_turn / 2}};
    CHECK(check_pair(box, tilted, .2) == Error::none);
    CHECK(check_pair(tilted, box, .21) == Error::insufficient_clearance);
    CHECK(check_pair(box, tilted, nan_value) == Error::invalid_input);
    return 0;
}
