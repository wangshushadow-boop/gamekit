#include "ground.hpp"
#include <chrono>
#include <iostream>

using namespace gamekit::navigation;
using Clock = std::chrono::steady_clock;

int main() {
    test::Ground floor;
    // 相邻隔板交替留出上下开口。
    for (int i = 0; i < 8; ++i) {
        const float x = i * 10.f;
        floor.rectangle(x, 0, x+8, 32);
        if (i == 7) break;
        const float z = i%2 ? 0.f : 26.f;
        floor.rectangle(x+8, z, x+10, z+6);
    }
    auto world = make_world();
    const auto before = Clock::now();
    if (world->rebuild(floor.geometry()) != Error::none) return 1;
    const auto built = Clock::now();
    constexpr int requests = 10000;
    std::size_t corners = 0;
    for (int i = 0; i < requests; ++i) {
        auto path = world->find_path({2,0,2.f+i%25}, {76,0,28.f-i%25});
        if (!path || !path.value.complete) return 1;
        corners += path.value.points.size();
    }
    const auto end = Clock::now();
    using Milliseconds = std::chrono::duration<double, std::milli>;
    std::cout << "bake_ms=" << Milliseconds(built-before).count()
              << " queries=" << requests << " query_ms=" << Milliseconds(end-built).count()
              << " corners=" << corners << '\n';
}
