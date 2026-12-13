#pragma once

#include <cstdint>
#include <functional>
#include <map>

namespace gamekit::mail {

using MailId = std::uint64_t;
using RecipientId = std::uint64_t;
using GrantAttachment = std::function<bool(MailId, RecipientId)>;

enum class Attachment { none, pending, claimed };
enum class ClaimResult { rejected, failed, claimed };

struct Delivery {
    RecipientId recipient = 0;
    Attachment attachment = Attachment::none;
    bool operator==(const Delivery&) const = default;
};

struct MailSnapshot {
    std::map<MailId, Delivery> messages;
    bool operator==(const MailSnapshot&) const = default;
};

class Mailbox {
public:
    Mailbox() = default;
    Mailbox(const Mailbox&) = delete;
    Mailbox& operator=(const Mailbox&) = delete;

    [[nodiscard]] bool deliver(MailId id, RecipientId recipient, bool has_attachment);
    [[nodiscard]] std::map<MailId, Attachment> inbox(RecipientId recipient) const;
    // 同步调用宿主，只有附件全部交付成功才标记已领取。
    [[nodiscard]] ClaimResult claim(MailId id, RecipientId recipient, const GrantAttachment& grant);
    [[nodiscard]] MailSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(MailSnapshot snapshot);

private:
    MailSnapshot state_;
    bool granting_ = false;
};

} // namespace gamekit::mail
