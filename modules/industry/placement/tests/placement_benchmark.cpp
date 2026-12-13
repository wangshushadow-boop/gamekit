#include "gamekit/placement/placement.hpp"
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::placement;
    using Clock = std::chrono::steady_clock;
    constexpr int count = 100000;
    const std::array obstacles{
        Obstacle{{{3, 1}, Circle{.5}}, .25},
        Obstacle{{{0, 4}, Rectangle{1, .5, .3}}, .5},
        Obstacle{{{1, 0}, Rectangle{.75, .75, -.4}}, .25}
    };
    int circle_passes = 0, plane_passes = 0;
    const auto start = Clock::now();
    for (int i = 0; i < count; ++i) {
        const double distance = 1. + (i % 100) * .01;
        if (check_circles({.75}, {.5}, distance, .25) == Error::none) ++circle_passes;
    }
    const auto middle = Clock::now();
    for (int i = 0; i < count; ++i) {
        const Footprint candidate{{i % 2 ? -2. : 1., 0}, Rectangle{1, .5, (i % 360) * .01}};
        if (check_placement(candidate, obstacles)) ++plane_passes;
    }
    const auto finish = Clock::now();
    if (circle_passes != count / 2 || plane_passes != count / 2) return 1;
    using Milliseconds = std::chrono::duration<double, std::milli>;
    std::cout << "iterations=" << count << " circle_ms=" << Milliseconds(middle - start).count()
              << " plane_ms=" << Milliseconds(finish - middle).count()
              << " circle_passes=" << circle_passes << " plane_passes=" << plane_passes << '\n';
}
