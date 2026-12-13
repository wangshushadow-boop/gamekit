#include "gamekit/action/action.hpp"
#include <iostream>

using namespace gamekit::action;

int main() {
    constexpr std::size_t body = 0, equipment = 1;
    constexpr Tags ready = 1;
    constexpr Policy rule{50, ready, 0};
    ActionGroups<ActionId, 2> actions;
    auto config = actions.config();
    if (!config.exclude(body, equipment) || !actions.apply_config(config)) return 1;
    if (!actions.start(body, 1, .25, rule, ready)) return 1;

    const auto decision = actions.decide(equipment, rule, ready, false, BufferMode::on_conflict);
    if (decision != Admission::buffer || !actions.offer(equipment, 2, rule.priority)) return 1;

    const auto checkpoint = actions.capture();
    actions.reset();
    if (!actions.restore(checkpoint)) return 1;

    actions.advance(body, .25);
    if (!actions.finish(body)) return 1;
    const auto next = actions.take(equipment);
    if (!next || !actions.start(equipment, *next, .1, rule, ready)) return 1;
    std::cout << "active=" << actions.timeline(equipment).id() << '\n';
}
