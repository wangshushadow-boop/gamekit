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

    CHECK(!tree.config(99));
    CHECK(tree.advance(10, 2) == AdvanceResult::unlocked);
    CHECK(tree.advance(40, 1) == AdvanceResult::rejected);
    auto technology = tree.config(40).value();
    technology.prerequisites = {10};
    CHECK(tree.validate_config(technology) && !tree.progress(40)->can_research);
    CHECK(tree.apply_config(technology) && tree.progress(40)->can_research);
    CHECK(tree.advance(40, 2) == AdvanceResult::progressed);
    CHECK(tree.apply_config({30, 1, {20}}) && !tree.progress(30)->can_research);
    const auto researching = tree.capture();
    const auto rejects_config = [&](const Technology& candidate) {
        return !tree.validate_config(candidate) && !tree.apply_config(candidate)
            && tree.capture() == researching;
    };
    CHECK(rejects_config({99, 1}));
    CHECK(rejects_config({20, 0}));
    CHECK(rejects_config({20, 1, {99}}));
    CHECK(rejects_config({20, 1, {10, 10}}));
    CHECK(rejects_config({20, 1, {30}}));
    CHECK(rejects_config({10, 3}));
    CHECK(rejects_config({10, 2, {20}}));
    CHECK(rejects_config({40, 1}));
    CHECK(rejects_config({40, 2}));
    CHECK(rejects_config({40, 5, {30}}));
    technology.required = 3;
    CHECK(tree.apply_config(technology) && tree.config(40) == technology);
    CHECK(tree.progress(40)->points == 2 && tree.progress(10)->unlocked());
    CHECK(!tree.restore(researching));
    CHECK(tree.advance(40, 1) == AdvanceResult::unlocked);
    CHECK(tree.advance(40, 1) == AdvanceResult::rejected);

    constexpr auto limit = std::numeric_limits<Points>::max();
    ResearchTree large({{1, limit}});
    CHECK(large.advance(1, limit - 1) == AdvanceResult::progressed);
    CHECK(large.advance(1, limit) == AdvanceResult::unlocked && large.progress(1)->points == limit);
}
