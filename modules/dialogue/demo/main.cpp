#include "gamekit/dialogue/dialogue.hpp"
#include <iostream>

int main() {
    using namespace gamekit::dialogue;
    const DialogueGraph graph({
        {1, {{10, 2, 7}, {11, 3, 8}}},
        {2, {}},
        {3, {}},
    });
    if (graph.options(1).status != Status::blocked) return 1;
    const ConditionId active[]{7};
    const auto options = graph.options(1, active);
    if (options.status != Status::ready || options.choices.size() != 1) return 1;
    const auto next = graph.choose(1, options.choices.front(), active);
    if (next != 2 || graph.options(*next).status != Status::ended) return 1;
    std::cout << "choice=" << options.choices.front() << " final_node=" << *next << '\n';
}
