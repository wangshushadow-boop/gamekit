#include "gamekit/placement/placement.hpp"
#include <array>
#include <iostream>
#include <numbers>

int main() {
    using namespace gamekit::placement;
    const std::array obstacles{
        Obstacle{{{2, 0}, Circle{.5}}, .25},
        Obstacle{{{0, 2.5}, Rectangle{1, .5}}, .5}
    };
    // 原方向挤占通道。转过 90 度后，第二个障碍前恰好剩下 0.5 的净距。
    const auto first = check_placement({{}, Rectangle{1.5, .5}}, obstacles);
    if (first.error != Error::insufficient_clearance || first.obstacle_index != 0) return 1;
    const auto rotated = check_placement({{}, Rectangle{1.5, .5, std::numbers::pi / 2}}, obstacles);
    if (!rotated) return 1;
    std::cout << "Insufficient clearance at obstacle " << first.obstacle_index
              << ". Rotated placement allowed.\n";
}
