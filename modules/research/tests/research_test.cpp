#include "gamekit/research/research.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::research;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

static bool invalid(const std::vector<Technology>& definitions) {
    try {
        ResearchTree tree(definitions);
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

int main() {
    CHECK(invalid({{0, 1}}));
    CHECK(invalid({{1, 0}}));
    CHECK(invalid({{1, 1}, {1, 2}}));
    CHECK(invalid({{1, 1, {2}}}));
    CHECK(invalid({{1, 1}, {2, 1, {1, 1}}}));
    CHECK(invalid({{1, 1, {1}}}));
    CHECK(invalid({{1, 1}, {2, 1, {3}}, {3, 1, {4}}, {4, 1, {2}}}));

    const std::vector<Technology> rules{{40, 5, {20, 30}}, {10, 2}, {20, 1, {10}}, {30, 1, {10}}};
    ResearchTree tree(rules), other(rules);
    const auto initial = tree.capture();
    CHECK(!tree.progress(99) && tree.advance(99, 1) == AdvanceResult::rejected);
    CHECK(tree.progress(10)->can_research && tree.advance(10, 0) == AdvanceResult::rejected);
    CHECK(!tree.progress(20)->can_research && tree.advance(20, 1) == AdvanceResult::rejected);
    CHECK(tree.capture() == initial);
    CHECK(tree.advance(10, 1) == AdvanceResult::progressed && !tree.progress(20)->can_research);
    CHECK(tree.advance(10, 1) == AdvanceResult::unlocked);
    CHECK(tree.advance(20, 1) == AdvanceResult::unlocked);
    CHECK(tree.advance(40, 1) == AdvanceResult::rejected);
    CHECK(tree.advance(30, 2) == AdvanceResult::unlocked);
    CHECK(tree.progress(40)->can_research && tree.advance(40, 4) == AdvanceResult::progressed);
    const auto saved = tree.capture();
    CHECK(other.capture() == initial && other.restore(saved) && other.capture() == saved);
    CHECK(other.advance(40, 2) == AdvanceResult::unlocked && other.progress(40)->points == 5);
    CHECK(!other.progress(40)->can_research && other.progress(40)->unlocked());
    CHECK(other.advance(40, 1) == AdvanceResult::rejected && tree.capture() == saved);
    CHECK(tree.restore(other.capture()) && tree.advance(40, 1) == AdvanceResult::rejected);

    const auto before = tree.capture();
    const auto rejects = [&](const Snapshot& snapshot) {
        return !tree.restore(snapshot) && tree.capture() == before;
    };
    CHECK(rejects({rules, {4, 2, 1}}));
    CHECK(rejects({rules, {6, 2, 1, 1}}));
    CHECK(rejects({rules, {4, 2, 0, 1}}));
    CHECK(rejects({rules, {5, 2, 1, 0}}));
    CHECK(rejects({rules, {5, 1, 1, 1}}));
    auto changed = saved;
    changed.technologies[0].prerequisites.clear();
    CHECK(rejects(changed));
    CHECK(tree.restore(initial) && tree.capture() == initial);

    constexpr auto limit = std::numeric_limits<Points>::max();
    ResearchTree large({{1, limit}});
    CHECK(large.advance(1, limit - 1) == AdvanceResult::progressed);
    CHECK(large.advance(1, limit) == AdvanceResult::unlocked && large.progress(1)->points == limit);
}
