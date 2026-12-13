#include "gamekit/mail/mail.hpp"
#include <utility>

namespace gamekit::mail {

bool Mailbox::deliver(MailId id, RecipientId recipient, bool has_attachment) {
    if (granting_ || !id || !recipient) return false;
    const auto attachment = has_attachment ? Attachment::pending : Attachment::none;
    return state_.messages.emplace(id, Delivery{recipient, attachment}).second;
}

std::map<MailId, Attachment> Mailbox::inbox(RecipientId recipient) const {
    std::map<MailId, Attachment> result;
    for (const auto& [id, mail] : state_.messages) {
        if (mail.recipient == recipient) result.emplace_hint(result.end(), id, mail.attachment);
    }
    return result;
}

ClaimResult Mailbox::claim(MailId id, RecipientId recipient, const GrantAttachment& grant) {
    if (granting_ || !grant) return ClaimResult::rejected;
    const auto it = state_.messages.find(id);
    if (it == state_.messages.end() || it->second.recipient != recipient ||
        it->second.attachment != Attachment::pending) return ClaimResult::rejected;

    // 回调期间禁止重入写操作，异常退出也要恢复可写状态。
    struct Reset {
        bool& flag;
        ~Reset() { flag = false; }
    } reset{granting_};
    granting_ = true;
    if (!grant(id, recipient)) return ClaimResult::failed;
    it->second.attachment = Attachment::claimed;
    return ClaimResult::claimed;
}

bool Mailbox::restore(MailSnapshot snapshot) {
    if (granting_) return false;
    for (const auto& [id, mail] : snapshot.messages) {
        if (!id || !mail.recipient) return false;
        if (mail.attachment != Attachment::none && mail.attachment != Attachment::pending &&
            mail.attachment != Attachment::claimed) return false;
    }
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::mail
