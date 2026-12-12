#include "gamekit/faction/faction.hpp"
#include <iostream>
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
    return 0;
}
