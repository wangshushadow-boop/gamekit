#include "gamekit/mail/mail.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::mail;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    Mailbox offline;
    constexpr auto limit = std::numeric_limits<MailId>::max();
    CHECK(!offline.deliver(0, 1, true) && !offline.deliver(1, 0, true));
    CHECK(offline.deliver(1, 5, true) && offline.deliver(2, 5, false));
    CHECK(offline.deliver(limit, limit, true));
    const auto pending = offline.capture();
    CHECK(!offline.deliver(1, 5, false) && !offline.deliver(1, 7, true));
    CHECK(offline.capture() == pending);

    Mailbox online;
    CHECK(online.restore(pending));
    CHECK(online.inbox(0).empty() && online.inbox(7).empty());
    const auto inbox = online.inbox(5);
    CHECK(inbox.size() == 2 && inbox.at(1) == Attachment::pending && inbox.at(2) == Attachment::none);
    int calls = 0;
    const auto grant = [&](MailId id, RecipientId recipient) {
        ++calls;
        return id == 1 && recipient == 5;
    };
    CHECK(online.claim(1, 7, grant) == ClaimResult::rejected);
    CHECK(online.claim(2, 5, grant) == ClaimResult::rejected);
    CHECK(online.claim(3, 5, grant) == ClaimResult::rejected);
    CHECK(online.claim(1, 5, {}) == ClaimResult::rejected);
    CHECK(calls == 0 && online.capture() == pending);

    const auto fail = [&](MailId, RecipientId) {
        ++calls;
        return false;
    };
    CHECK(online.claim(1, 5, fail) == ClaimResult::failed);
    CHECK(calls == 1 && online.capture() == pending);
    try {
        (void)online.claim(1, 5, [](MailId, RecipientId) -> bool { throw std::runtime_error("grant"); });
        CHECK(false);
    } catch (const std::runtime_error&) {
        CHECK(online.capture() == pending);
    }
    const auto retry = [&](MailId id, RecipientId recipient) {
        return online.claim(1, 5, grant) == ClaimResult::rejected
            && online.claim(limit, limit, grant) == ClaimResult::rejected
            && !online.deliver(3, 5, true) && !online.restore({})
            && online.capture() == pending && grant(id, recipient);
    };
    CHECK(online.claim(1, 5, retry) == ClaimResult::claimed);
    CHECK(online.inbox(5).at(1) == Attachment::claimed && inbox.at(1) == Attachment::pending);
    CHECK(!online.deliver(1, 5, true) && online.claim(1, 5, grant) == ClaimResult::rejected);
    CHECK(offline.capture() == pending);
    const auto claimed = online.capture();
    CHECK(offline.restore(claimed) && offline.claim(1, 5, grant) == ClaimResult::rejected);
    CHECK(calls == 2);
    CHECK(offline.claim(limit, limit, [](MailId id, RecipientId to) {
        return id == limit && to == limit;
    }) == ClaimResult::claimed);
    CHECK(online.capture() == claimed);

    const auto rejects = [&](MailId id, Delivery delivery) {
        auto invalid = pending;
        invalid.messages[id] = delivery;
        return !online.restore(invalid) && online.capture() == claimed;
    };
    CHECK(rejects(0, {5, Attachment::none}));
    CHECK(rejects(3, {0, Attachment::pending}));
    CHECK(rejects(3, {5, static_cast<Attachment>(99)}));
    CHECK(online.restore({}) && online.capture().messages.empty());
    return 0;
}
