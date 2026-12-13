#include "gamekit/faction/faction.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::faction;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

static bool rejected(const std::vector<std::string>& ids, const std::vector<RelationRule>& rules = {}) {
    try {
        FactionRelations invalid(ids, rules);
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

int main() {
    const std::vector<std::string> ids{"a", "b", "c", "d"};
    const std::vector<RelationRule> rules{
        {"a", "b", Relation::hostile, Direction::both},
        {"a", "c", Relation::friendly},
        {"b", "c", Relation::hostile},
        {"c", "b", Relation::friendly},
        {"c", "d", Relation::neutral}
    };
    const FactionRelations table(ids, rules);
    CHECK(table.contains("a") && !table.contains("A") && !table.contains(""));
    CHECK(table.relation("a", "a") == Relation::friendly);
    CHECK(table.relation("a", "b") == Relation::hostile);
    CHECK(table.relation("b", "a") == Relation::hostile);
    CHECK(table.relation("a", "c") == Relation::friendly);
    CHECK(table.relation("c", "a") == Relation::neutral);
    CHECK(table.relation("b", "c") == Relation::hostile);
    CHECK(table.relation("c", "b") == Relation::friendly);
    CHECK(table.relation("c", "d") == Relation::neutral);
    CHECK(table.relation("d", "a") == Relation::neutral);
    CHECK(table.relation("a", "unknown") == Relation::neutral);
    CHECK(table.relation("unknown", "a") == Relation::neutral);
    CHECK(table.relation("unknown", "unknown") == Relation::neutral);
    CHECK(table.relation("", "") == Relation::neutral && !table.contains("unknown"));

    const FactionRelations isolated({"a", "b"});
    CHECK(isolated.relation("a", "b") == Relation::neutral);
    CHECK(!isolated.contains("c"));
    const FactionRelations rebuilt(ids, std::vector<RelationRule>(rules.rbegin(), rules.rend()));
    for (const auto& from : ids)
        for (const auto& to : ids)
            CHECK(rebuilt.relation(from, to) == table.relation(from, to));

    CHECK(rejected({}));
    CHECK(rejected({""}));
    CHECK(rejected({"a b"}));
    CHECK(rejected({std::string("a\0b", 3)}));
    CHECK(rejected({"a", "a"}));
    CHECK(rejected(ids, {{"unknown", "a", Relation::friendly}}));
    CHECK(rejected(ids, {{"a", "unknown", Relation::hostile}}));
    CHECK(rejected(ids, {{"a", "a", Relation::hostile}}));
    CHECK(rejected(ids, {{"a", "b", static_cast<Relation>(99)}}));
    CHECK(rejected(ids, {{"a", "b", Relation::hostile, static_cast<Direction>(99)}}));
    CHECK(rejected(ids, {rules[1], rules[1]}));
    CHECK(rejected(ids, {rules[4], {"c", "d", Relation::hostile}}));
    CHECK(rejected(ids, {rules[0], {"b", "a", Relation::friendly}}));
    CHECK(rejected(ids, {{"b", "a", Relation::hostile}, rules[0]}));
    CHECK(table.relation("a", "b") == Relation::hostile);

    FactionRelations live(ids, rules);
    auto updated = live.config();
    CHECK(updated.size() == rules.size() && updated.front().direction == Direction::both);
    updated.front().relation = Relation::friendly;
    updated.front().direction = Direction::one_way;
    CHECK(live.validate_config(updated));
    CHECK(live.relation("a", "b") == Relation::hostile);
    CHECK(live.apply_config(updated));
    CHECK(live.relation("a", "b") == Relation::friendly);
    CHECK(live.relation("b", "a") == Relation::neutral);
    CHECK(live.relation("c", "b") == Relation::friendly);

    updated.front().relation = Relation::hostile;
    updated.push_back({"b", "a", Relation::friendly, Direction::both});
    CHECK(!live.validate_config(updated) && !live.apply_config(updated));
    CHECK(!live.apply_config({{"a", "unknown", Relation::hostile}}));
    CHECK(!live.contains("unknown"));
    CHECK(live.config().front().relation == Relation::friendly);
    CHECK(live.relation("a", "b") == Relation::friendly);
    CHECK(live.relation("b", "a") == Relation::neutral);
    CHECK(live.apply_config({}) && live.config().empty());
    CHECK(live.relation("a", "b") == Relation::neutral);
    for (const auto& id : ids)
        CHECK(live.contains(id) && live.relation(id, id) == Relation::friendly);

    FactionRelations runtime(ids, rules);
    std::vector<RelationChange> changes;
    CHECK(runtime.advance(5));
    CHECK(runtime.set_override({"a", "b", Relation::neutral, Direction::both}, 10, &changes));
    CHECK((changes == std::vector<RelationChange>{
        {"a", "b", Relation::hostile, Relation::neutral, 5},
        {"b", "a", Relation::hostile, Relation::neutral, 5}}));
    CHECK(runtime.relation("a", "b") == Relation::neutral && runtime.relation("b", "a") == Relation::neutral);
    CHECK(runtime.set_override({"a", "b", Relation::friendly}, 12, &changes));
    CHECK((changes == std::vector<RelationChange>{{"a", "b", Relation::neutral, Relation::friendly, 5}}));
    CHECK(runtime.set_override({"a", "b", Relation::friendly}, 15, &changes) && changes.empty());
    CHECK(runtime.relation("b", "a") == Relation::neutral && runtime.config() == rules);

    // 被覆盖的方向只更新底表，其他方向的新增、修改、删除立即通知。
    auto revised = rules;
    revised[0] = {"b", "a", Relation::friendly};
    revised[1].relation = Relation::hostile;
    revised.pop_back();
    revised.erase(revised.begin() + 2);
    revised.push_back({"d", "a", Relation::friendly});
    CHECK(runtime.apply_config(revised, &changes));
    CHECK((changes == std::vector<RelationChange>{
        {"a", "c", Relation::friendly, Relation::hostile, 5},
        {"b", "c", Relation::hostile, Relation::neutral, 5},
        {"d", "a", Relation::neutral, Relation::friendly, 5}}));
    CHECK(runtime.relation("a", "b") == Relation::friendly && runtime.relation("b", "a") == Relation::neutral);
    const auto saved = runtime.capture();
    const auto previous_changes = changes;
    CHECK(!runtime.advance(4, &changes));
    CHECK(!runtime.set_override({"a", "b", Relation::hostile, Direction::both}, 5, &changes));
    CHECK(!runtime.set_override({"a", "a"}, 20, &changes));
    CHECK(!runtime.set_override({"unknown", "a"}, 20, &changes));
    CHECK(!runtime.set_override({"a", "unknown", Relation::neutral, Direction::both}, 20, &changes));
    CHECK(!runtime.set_override({"a", "b", static_cast<Relation>(99)}, 20, &changes));
    CHECK(!runtime.set_override({"a", "b", Relation::friendly, static_cast<Direction>(99)}, 20, &changes));
    CHECK(!runtime.apply_config({rules[0], rules[0]}, &changes));
    CHECK(runtime.capture() == saved && changes == previous_changes);

    CHECK(runtime.advance(9, &changes) && changes.empty());
    CHECK(runtime.advance(10, &changes));
    CHECK((changes == std::vector<RelationChange>{{"b", "a", Relation::neutral, Relation::friendly, 10}}));
    CHECK(runtime.advance(10, &changes) && changes.empty());
    CHECK(runtime.advance(12) && runtime.relation("a", "b") == Relation::friendly);
    CHECK(runtime.advance(15) && runtime.relation("a", "b") == Relation::neutral);
    CHECK(runtime.capture().overrides.empty());

    FactionRelations resumed(ids, revised);
    CHECK(resumed.restore(saved) && resumed.capture() == saved);
    CHECK(resumed.advance(20, &changes));
    CHECK((changes == std::vector<RelationChange>{
        {"b", "a", Relation::neutral, Relation::friendly, 10},
        {"a", "b", Relation::friendly, Relation::neutral, 15}}));
    CHECK(resumed.advance(20, &changes) && changes.empty());
    CHECK(resumed.set_override({"b", "a", Relation::friendly}, 25, &changes) && changes.empty());
    CHECK(resumed.advance(25, &changes) && changes.empty() && resumed.capture().overrides.empty());

    const auto current = resumed.capture();
    auto corrupt = saved;
    corrupt.overrides.back().expires_at = saved.now;
    CHECK(!resumed.restore(corrupt));
    corrupt = saved;
    corrupt.overrides.push_back(saved.overrides.front());
    CHECK(!resumed.restore(corrupt));
    corrupt = saved;
    corrupt.overrides.back().target = "unknown";
    CHECK(!resumed.restore(corrupt));
    corrupt = saved;
    corrupt.overrides.back().target = corrupt.overrides.back().source;
    CHECK(!resumed.restore(corrupt));
    corrupt = saved;
    corrupt.overrides.back().relation = static_cast<Relation>(99);
    CHECK(!resumed.restore(corrupt));
    corrupt = saved;
    corrupt.factions.pop_back();
    CHECK(!resumed.restore(corrupt));
    corrupt = saved;
    corrupt.rules.clear();
    CHECK(!resumed.restore(corrupt));
    CHECK(resumed.capture() == current);

    // 与底表相同的覆盖也应屏蔽之后的底表变化，直到到期。
    constexpr auto last = std::numeric_limits<Tick>::max();
    CHECK(resumed.set_override({"d", "c", Relation::neutral, Direction::both}, last, &changes));
    CHECK(changes.empty());
    revised.push_back({"d", "c", Relation::hostile, Direction::both});
    CHECK(resumed.apply_config(revised, &changes) && changes.empty());
    CHECK(resumed.advance(last, &changes));
    CHECK((changes == std::vector<RelationChange>{
        {"c", "d", Relation::neutral, Relation::hostile, last},
        {"d", "c", Relation::neutral, Relation::hostile, last}}));
    return 0;
}
