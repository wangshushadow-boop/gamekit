#include "gamekit/combat/combat.hpp"
#ifdef GAMEKIT_COMBAT_YAML
#include "gamekit/combat/template_loader.hpp"
#endif
#include <iostream>

using namespace gamekit::combat;

int main(int argc, char** argv) {
    Rule rule{COMBAT_ATTACK_MINUS_DEFENSE, 100, 1.8f, 60, 1, 1, 0, 2, COMBAT_OFFENSE_ALL,
              {COMBAT_ARMOR, COMBAT_RESISTANCE, COMBAT_BLOCK}};
#ifdef GAMEKIT_COMBAT_YAML
    if (argc == 2) {
        std::string diagnostic;
        auto loaded = load_template(argv[1], &diagnostic);
        if (!loaded) {
            std::cerr << diagnostic << '\n';
            return 1;
        }
        rule = loaded.value.rule;
    } else if (argc != 1) return 1;
#else
    (void)argv;
    if (argc != 1) return 1;
#endif
    const AttackInput input{{COMBAT_HIT_GEOMETRY, 0, 1.5f, 0, .5f}, {20, .5f}, {5, 0, 0, .5f, .5f}};
    AttackResult result{};
    if (resolve_attack(rule, input, result) != COMBAT_OK) return 1;
    std::cout << "命中 " << result.hit << " 原始伤害 " << result.raw_damage
              << " 最终伤害 " << result.final_damage << '\n';
    return 0;
}
