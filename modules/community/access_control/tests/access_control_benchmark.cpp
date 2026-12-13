#include "gamekit/access_control/access_control.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::access_control;
    constexpr ResourceId count = 10000;
    constexpr int rounds = 100;
    AccessControl access({7, 1, 3, 4, 32});
    for (ResourceId id = 1; id <= count; ++id) {
        if (access.create(id, AccessScope::private_access, 1) != Error::none ||
            access.grant(id, {1}, 1, 2, 3) != Error::none) return 1;
    }
    std::uint64_t accepted = 0;
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < rounds; ++i) {
        for (ResourceId id = 1; id <= count; ++id)
            accepted += access.allows(id, {2 + (id + i) % 2}, 3);
    }
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    std::cout << "queries=" << count * rounds << " accepted=" << accepted
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return accepted == count * rounds / 2 ? 0 : 1;
}
