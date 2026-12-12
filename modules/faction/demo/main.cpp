#include "gamekit/faction/faction.hpp"
#include <iostream>

int main() {
    using namespace gamekit::faction;
    const FactionRelations factions({"guards", "traders", "outlaws"}, {
        {"guards", "outlaws", Relation::hostile, Direction::both},
        {"guards", "traders", Relation::friendly}
    });
    const bool pursue = factions.relation("guards", "outlaws") == Relation::hostile;
    const bool protect = factions.relation("guards", "traders") == Relation::friendly;
    const bool return_favor = factions.relation("traders", "guards") == Relation::friendly;
    std::cout << std::boolalpha << "guards pursue outlaws: " << pursue
              << "\nguards protect traders: " << protect
              << "\ntraders protect guards: " << return_favor << '\n';
    return pursue && protect && !return_favor ? 0 : 1;
}
