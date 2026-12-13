#include "gamekit/needs/needs.hpp"

#include <iostream>

int main() {
    using namespace gamekit::needs;
    constexpr Bounds range{0, 100};
    // 睡眠期间饱食度继续下降，休息度逐步恢复。
    const auto satiety = advance(35, range, -2, 8);
    const auto rest = advance(30, range, 10, 8);
    if (!satiety || !rest) return 1;
    std::cout << "satiety=" << *satiety << " rest=" << *rest << '\n';
    return *satiety == 19 && *rest == 100 ? 0 : 1;
}
