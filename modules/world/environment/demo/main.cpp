#include "gamekit/environment/environment.hpp"
#include <iostream>

int main() {
    using namespace gamekit::environment;
    // 温度先低于下限，进入室内回暖，最后高于上限。
    constexpr Interval temperatures[]{{-5, 2}, {20, 4}, {34, 0.5}};
    const auto exposure = calculate_exposure({0, 30}, temperatures);
    if (!exposure) return 1;
    std::cout << "cold_degree_seconds=" << exposure->below
              << " heat_degree_seconds=" << exposure->above << '\n';
    return *exposure == Exposure{10, 2} ? 0 : 1;
}
