#include "gamekit/mail/mail.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::mail;
    using Clock = std::chrono::steady_clock;
    constexpr MailId count = 1000;
    std::array<double, 100> samples{};
    for (auto& ms : samples) {
        Mailbox mailbox;
        MailId grants = 0;
        const GrantAttachment grant = [&](MailId id, RecipientId recipient) {
            ++grants;
            return id == grants && recipient == 1;
        };
        const auto start = Clock::now();
        for (MailId id = 1; id <= count; ++id)
            if (!mailbox.deliver(id, 1, true)) return 1;
        for (MailId id = 1; id <= count; ++id) {
            if (mailbox.claim(id, 1, grant) != ClaimResult::claimed ||
                mailbox.claim(id, 1, grant) != ClaimResult::rejected) return 1;
        }
        ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (grants != count) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "rounds=" << samples.size() << " messages=" << count
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94]
              << " p99_ms=" << samples[98] << '\n';
}
