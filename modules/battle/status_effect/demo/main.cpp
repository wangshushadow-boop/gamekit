#include "gamekit/status_effect/status_effect.hpp"
#include <iostream>

int main() {
    using namespace gamekit::status_effect;
    EffectSet effects;
    const EffectDefinition poison{1, 3, 1, 4, StackPolicy::stack, 3};
    const auto id = effects.apply(poison, 42);
    if (!id || effects.apply(poison, 42) != id) return 1;
    Events events;
    if (!effects.advance(3, &events)) return 1;

    // 消费事件时效果可能已经过期，使用事件携带的层数。
    int damage = 0;
    for (const auto& event : events)
        if (event.kind == EventKind::tick) damage += 2 * event.stacks;
    std::cout << "damage=" << damage << '\n';
    return damage == 12 && effects.instances().empty() ? 0 : 1;
}
