#include "gamekit/instance/instance.hpp"
#include <iostream>

int main() {
    using namespace gamekit::instance;
    Challenge challenge(10, 2);
    const auto run = challenge.run();
    if (!challenge.admit(run, 7, true) || challenge.admit(run, 8, true)) return 1;
    if (challenge.advance(run, 7, 1) != AdvanceResult::progressed) return 1;
    if (!challenge.admit(run, 7, true) || challenge.advance(run, 7, 2) != AdvanceResult::completed)
        return 1;
    std::cout << "party=" << challenge.party() << " cleared=" << challenge.cleared() << '\n';
    if (!challenge.reset(run) || challenge.admit(run, 7, true)) return 1;
    if (!challenge.admit(challenge.run(), 8, true) || challenge.cleared() != 0) return 1;
    std::cout << "generation=" << challenge.run().generation << " party=" << challenge.party() << '\n';
}
