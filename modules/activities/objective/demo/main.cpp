#include "gamekit/objective/contribution.hpp"
#include "gamekit/objective/objective.hpp"
#include <initializer_list>
#include <iostream>

int main() {
    using namespace gamekit::objective;
    constexpr auto lake = 1u, ridge = 4u;
    Counter visits(3);
    Discovery places(lake | ridge);
    unsigned unlocked = 0;
    for (auto place : {lake, ridge, lake, ridge}) {
        if (visits.add() == Update::completed) {
            ++unlocked;
            std::cout << "Achievement unlocked: three visits\n";
        }
        if (places.discover(place) == Update::completed) {
            ++unlocked;
            std::cout << "Achievement unlocked: all places discovered\n";
        }
    }
    Discovery loaded(lake | ridge);
    if (!loaded.restore(places.capture()) || loaded.discover(ridge) != Update::unchanged) return 1;
    std::cout << "Places: " << loaded.current() << '/' << loaded.target() << '\n';
    if (unlocked != 2 || !visits.complete() || !loaded.complete()) return 1;

    ContributionLedger ledger(7, 2);
    Counter stage(5);
    const Contribution delivery{7, 2, 10, 1, 41, 6};
    if (ledger.record(delivery) == ContributionResult::recorded) stage.add(delivery.amount);
    if (ledger.record(delivery) != ContributionResult::duplicate) return 1;
    std::cout << "Stage: " << stage.current() << '/' << stage.target()
              << " contribution: " << ledger.total(10, 1) << '\n';
    return stage.complete() && ledger.total(10, 1) == 6 ? 0 : 1;
}
