#include "gamekit/interaction/interaction.hpp"
#include <array>
#include <iostream>

int main() {
    using namespace gamekit::interaction;
    const std::array targets{
        Candidate{.id = 1, .distance = .8, .available = false},
        Candidate{.id = 2, .distance = 1, .facing_cos = .9},
        Candidate{.id = 3, .distance = 2.5, .radius = .5, .facing_cos = .6, .priority = 1}};
    Query query{.reach = 2, .min_facing_cos = .5};
    const auto selected = query.select(targets);
    if (!selected || selected.id != 3) return 1;
    std::cout << "selected=" << selected.id << '\n';

    // 执行前按原编号复核，失效后不自动切换。
    query.target = selected.id;
    auto updated = targets;
    updated.back().available = false;
    if (query.select(updated).error != Error::unavailable) return 1;
    std::cout << "target unavailable\n";
}
