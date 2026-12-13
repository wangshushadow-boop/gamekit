#include "gamekit/profession/profession.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::profession;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

bool invalid(const std::vector<Definition>& definitions) {
    try {
        ProfessionSet professions(definitions);
        return false;
    } catch (const std::invalid_argument&) { return true; }
}

int main() {
    CHECK(invalid({}) && invalid({{0, {1}}}) && invalid({{1, {1}}, {1, {2}}}));
    CHECK(invalid({{1, {}}}) && invalid({{1, {0}}}) && invalid({{1, {-1}}}));
    CHECK(invalid({{1, {1, 1}}}) && invalid({{1, {2, 1}}}));

    constexpr auto limit = std::numeric_limits<Proficiency>::max();
    const std::vector<Definition> definitions{{1, {10, 20, 30}}, {2, {5, limit}}, {3, {1}}};
    ProfessionSet first(definitions), second(definitions);
    const auto empty = first.capture();
    CHECK(!first.learn(0) && !first.learn(4) && !first.progress(4));
    CHECK(!first.practice(4, 1) && !first.practice(1, 1) && !first.progress(1));
    CHECK(first.capture() == empty);
    CHECK(first.learn(1) && first.learn(2));
    CHECK((first.progress(1) == Progress{0, 0}));
    CHECK(first.practice(1, 9) && (first.progress(1) == Progress{9, 0}));
    CHECK(first.practice(1, 1) && (first.progress(1) == Progress{10, 1}));
    CHECK((first.progress(2) == Progress{0, 0}));
    CHECK(first.practice(2, 5) && (first.progress(2) == Progress{5, 1}));
    const auto saved = first.capture();
    CHECK(!first.learn(1) && !first.practice(1, 0) && !first.practice(2, -1));
    CHECK(first.capture() == saved && second.capture() == empty);
    CHECK(first.practice(1, limit) && (first.progress(1) == Progress{30, 3}));
    CHECK(!first.practice(1, 1) && (first.progress(2) == Progress{5, 1}));
    CHECK(first.practice(2, limit) && (first.progress(2) == Progress{limit, 2}));

    CHECK(second.restore(saved) && second.capture() == saved && !second.progress(3));
    CHECK((second.progress(1) == Progress{10, 1}));
    CHECK(second.practice(1, 20) && second.progress(1) == first.progress(1));
    const auto before = first.capture();
    const auto rejects = [&](const Snapshot& candidate) {
        return !first.restore(candidate) && first.capture() == before;
    };
    auto bad = saved;
    bad.at(2).proficiency = -1;
    CHECK(rejects(bad));
    bad = saved;
    bad.at(3).proficiency = 2;
    CHECK(rejects(bad));
    bad = saved;
    bad.at(2).thresholds.front() = 6;
    CHECK(rejects(bad));
    bad = saved;
    bad.erase(3);
    CHECK(rejects(bad));
    bad.emplace(4, saved.at(3));
    CHECK(rejects(bad));
    CHECK(first.restore(empty) && !first.progress(1) && first.learn(1));

    CHECK(!second.config(4));
    auto updated = second.config(1);
    CHECK(updated && updated->id == 1 && updated->thresholds == definitions.front().thresholds);
    updated->thresholds = {15, 30, 40};
    const auto capped = second.capture();
    CHECK(second.validate_config(*updated) && second.capture() == capped);
    CHECK(second.apply_config(*updated) && (second.progress(1) == Progress{30, 2}));
    CHECK(second.practice(1, limit) && (second.progress(1) == Progress{40, 3}));
    CHECK((second.progress(2) == Progress{5, 1}) && !second.progress(3));
    const auto tuned = second.capture();
    CHECK(!second.restore(capped) && second.capture() == tuned);
    for (const auto& candidate : std::vector<Definition>{{4, {1}}, {1, {}}, {1, {0, 40}},
                                                        {1, {40, 40}}, {1, {50, 40}}, {1, {39}}}) {
        CHECK(!second.validate_config(candidate) && !second.apply_config(candidate));
        CHECK(second.capture() == tuned);
    }
    CHECK(second.apply_config({3, {2}}) && !second.progress(3));
    CHECK(second.learn(3) && second.practice(3, 1) && (second.progress(3) == Progress{1, 0}));
}
