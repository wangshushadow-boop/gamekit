#include "gamekit/ability/ability.hpp"
#include <iostream>

int main() {
    using namespace gamekit::ability;
    AbilitySet abilities;
    AbilityDefinition blink{"blink", {{"mana", 10}}};
    blink.required_tags = 1;
    blink.cooldown_s = 2;
    if (!abilities.grant({blink, 42})) return 1;

    Resource mana{"mana", 20};
    const ActivationContext context{1, {&mana, 1}, 42};
    const auto plan = abilities.prepare_activate("blink", context);
    if (!plan || plan.costs().size() != 1) return 1;
    const double remaining = mana.available - plan.costs().front().amount;
    if (abilities.commit(plan) != Error::none) return 1;
    mana.available = remaining;
    std::cout << plan.id() << " mana=" << mana.available << '\n';
    return abilities.advance(2) && abilities.can_activate("blink", context) == Error::none ? 0 : 1;
}
