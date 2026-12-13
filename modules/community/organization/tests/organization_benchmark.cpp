#include "gamekit/organization/organization.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::organization;
    using Clock = std::chrono::steady_clock;
    constexpr MemberId count = 10000;
    OrganizationManager teams({1, 2, {1, 2}});
    for (MemberId i = 1; i <= count; ++i) {
        const auto first = i - (i - 1) % 100;
        const auto organization = count + first;
        if (i == first) {
            if (teams.create(organization, first) != Error::none) return 1;
        } else if (teams.invite(first, i) != Error::none ||
                   teams.accept(i, organization) != Error::none) return 1;
    }

    std::array<double, 100> samples{};
    std::uint64_t leaders = 0;
    for (auto& sample : samples) {
        const auto begin = Clock::now();
        for (MemberId i = 1; i <= count; ++i) {
            const auto* member = teams.membership(i);
            if (!member) return 1;
            leaders += member->role == 1;
        }
        sample = std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "members=" << count << " rounds=" << samples.size() << " leaders_found=" << leaders
              << " batch_us_p50=" << samples[49] << " p95=" << samples[94] << " p99=" << samples[98] << '\n';
    return leaders == (count / 100) * samples.size() ? 0 : 1;
}
