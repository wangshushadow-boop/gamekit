#include "gamekit/faction/faction.hpp"
#include <iostream>

int main() {
    using namespace gamekit::faction;
    FactionRelations factions({"guards", "traders", "outlaws"}, {
        {"guards", "outlaws", Relation::hostile, Direction::both},
        {"guards", "traders", Relation::friendly}
    });
    const bool pursue = factions.relation("guards", "outlaws") == Relation::hostile;
    const bool protect = factions.relation("guards", "traders") == Relation::friendly;
    const bool return_favor = factions.relation("traders", "guards") == Relation::friendly;
    std::cout << std::boolalpha << "guards pursue outlaws: " << pursue
              << "\nguards protect traders: " << protect
              << "\ntraders protect guards: " << return_favor << '\n';
    std::vector<RelationChange> changes;
    if (!factions.set_override({"guards", "outlaws", Relation::neutral, Direction::both}, 10, &changes))
        return 1;
    std::cout << "temporary changes: " << changes.size() << '\n';
    if (changes.size() != 2 || !factions.advance(10, &changes)) return 1;
    std::cout << "expired changes: " << changes.size() << '\n';
    return pursue && protect && !return_favor && changes.size() == 2 &&
           factions.relation("guards", "outlaws") == Relation::hostile ? 0 : 1;
}
