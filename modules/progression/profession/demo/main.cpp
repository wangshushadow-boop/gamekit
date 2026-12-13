#include "gamekit/profession/profession.hpp"

#include <iostream>

int main() {
    using namespace gamekit::profession;
    constexpr ProfessionId mining = 1, crafting = 2;
    const std::vector<Definition> definitions{{mining, {10, 30}}, {crafting, {5, 15}}};
    ProfessionSet player(definitions);
    if (!player.learn(mining) || !player.learn(crafting)) return 1;
    if (!player.practice(mining, 10) || !player.practice(crafting, 4)) return 1;

    ProfessionSet loaded(definitions);
    if (!loaded.restore(player.capture()) || !loaded.practice(crafting, 11)) return 1;
    const auto ore = loaded.progress(mining);
    const auto tool = loaded.progress(crafting);
    if (ore != Progress{10, 1} || tool != Progress{15, 2}) return 1;
    std::cout << "mining_level=" << ore->level << " crafting_level=" << tool->level << '\n';
}
