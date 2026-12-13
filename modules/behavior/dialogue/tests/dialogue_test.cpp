#include "gamekit/dialogue/dialogue.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::dialogue;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

bool rejects(const std::vector<Node>& nodes) {
    try {
        const DialogueGraph graph(nodes);
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

int main() {
    CHECK(rejects({}));
    CHECK(rejects({{0, {}}}));
    CHECK(rejects({{1, {}}, {1, {}}}));
    CHECK(rejects({{1, {{0, 1}}}}));
    CHECK(rejects({{1, {{2, 1}, {2, 1, 8}}}}));
    CHECK(rejects({{1, {{2, 0}}}}));
    CHECK(rejects({{1, {{2, 9, 8}}}}));

    constexpr auto end = std::numeric_limits<NodeId>::max();
    DialogueGraph graph({
        {1, {{9, 2, 7}, {3, end, 8}}},
        {2, {{9, 1}, {4, end}}},
        {end, {}},
    });
    CHECK(graph.options(0).status == Status::unknown_node);
    CHECK(graph.options(42).status == Status::unknown_node);
    CHECK(!graph.choose(42, 9));
    const auto blocked = graph.options(1);
    CHECK(blocked.status == Status::blocked && blocked.choices.empty());
    const ConditionId active[]{8, 7, 7, 99};
    const auto ready = graph.options(1, active);
    CHECK(ready.status == Status::ready);
    CHECK((ready.choices == std::vector<ChoiceId>{9, 3}));

    // 点击时条件可能已改变，不能沿用展示时的选项。
    const ConditionId remaining[]{8};
    CHECK(graph.options(1, remaining).choices == std::vector<ChoiceId>{3});
    CHECK(!graph.choose(1, 9, remaining));
    CHECK(!graph.choose(1, 0, active) && !graph.choose(1, 4, active));
    CHECK(graph.choose(1, 3, remaining) == end);
    CHECK(graph.choose(1, 9, active) == 2);
    CHECK(graph.choose(2, 9) == 1 && graph.choose(2, 4) == end);
    const auto finished = graph.options(end, active);
    CHECK(finished.status == Status::ended && finished.choices.empty());
    CHECK(!graph.choose(end, 9, active));

    const DialogueGraph other(std::vector<Node>{{1, {{9, 1}}}});
    CHECK(other.choose(1, 9) == 1);
    CHECK(!graph.choose(1, 9) && graph.choose(1, 9, active) == 2);

    CHECK(!graph.config(42));
    auto node = graph.config(1);
    CHECK(node && node->id == 1 && node->choices.size() == 2);
    node->choices = {{9, end, 8}, {5, 1}};
    CHECK(graph.validate_config(*node));
    CHECK(!graph.choose(1, 9, remaining) && graph.choose(1, 3, remaining) == end);
    CHECK(graph.apply_config(*node));
    CHECK((graph.options(1, remaining).choices == std::vector<ChoiceId>{9, 5}));
    CHECK(!graph.choose(1, 3, remaining) && graph.choose(1, 9, remaining) == end);
    CHECK(graph.choose(1, 5) == 1 && graph.choose(2, 9) == 1);

    for (const Node& invalid : std::vector<Node>{
             {42, {}}, {1, {{0, 1}}}, {1, {{5, 1}, {5, 2}}}, {1, {{5, 2}, {6, 42}}}}) {
        CHECK(!graph.validate_config(invalid));
        CHECK(!graph.apply_config(invalid));
        CHECK(!graph.config(42) && graph.choose(1, 5) == 1);
        CHECK(!graph.choose(1, 9) && graph.choose(1, 9, remaining) == end);
    }
    CHECK(graph.apply_config({1, {}}));
    CHECK(graph.choose(2, 9) == 1 && graph.options(1).status == Status::ended);
}
