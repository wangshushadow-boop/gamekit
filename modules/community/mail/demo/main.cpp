#include "gamekit/mail/mail.hpp"
#include <iostream>

int main() {
    using namespace gamekit::mail;
    Mailbox offline;
    if (!offline.deliver(10, 7, true)) return 1;
    Mailbox online;
    if (!online.restore(offline.capture())) return 1;

    int free_slots = 0;
    const auto grant = [&](MailId id, RecipientId recipient) {
        if (id != 10 || recipient != 7 || !free_slots) return false;
        --free_slots;
        return true;
    };
    if (online.claim(10, 7, grant) != ClaimResult::failed) return 1;
    free_slots = 2;
    if (online.claim(10, 7, grant) != ClaimResult::claimed ||
        online.claim(10, 7, grant) != ClaimResult::rejected || free_slots != 1) return 1;
    std::cout << "mail=10 recipient=7 claimed=1 free_slots=" << free_slots << '\n';
}
