#pragma once

#include <cstdint>
#include <map>

namespace gamekit::contract {

using ContractId = std::uint64_t;
using PartyId = std::uint64_t;
using DeliveryId = std::uint64_t;
using Tick = std::uint64_t;

struct Terms {
    ContractId id;
    PartyId issuer;
    PartyId contractor;
    std::uint64_t required;
    Tick issued_at;
    Tick due_at;
    bool operator==(const Terms&) const = default;
};

struct ContractConfig {
    std::uint64_t required;
    Tick due_at;
    bool operator==(const ContractConfig&) const = default;
};

struct Receipt {
    std::uint64_t quantity;
    Tick tick;
    bool operator==(const Receipt&) const = default;
};

struct ContractSnapshot {
    Terms terms;
    Tick now;
    std::map<DeliveryId, Receipt> receipts;
    bool operator==(const ContractSnapshot&) const = default;
};

enum class Status { active, fulfilled, breached };
enum class AdvanceResult { rejected, accepted, breached };
enum class DeliveryResult { rejected, duplicate, accepted, fulfilled };

class Contract {
public:
    explicit Contract(Terms terms);
    [[nodiscard]] ContractConfig config() const noexcept { return {state_.terms.required, state_.terms.due_at}; }
    [[nodiscard]] bool validate_config(const ContractConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(ContractConfig config) noexcept;
    // 宿主先推进绝对刻度，再提交交付。首次跨过截止刻度且未履约时返回 breached。
    [[nodiscard]] AdvanceResult advance(Tick now) noexcept;
    [[nodiscard]] DeliveryResult deliver(PartyId contractor, DeliveryId id, std::uint64_t quantity);
    [[nodiscard]] Status status() const noexcept;
    [[nodiscard]] std::uint64_t delivered() const noexcept { return delivered_; }
    [[nodiscard]] ContractSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(ContractSnapshot snapshot);

private:
    ContractSnapshot state_;
    std::uint64_t delivered_ = 0;
};

} // namespace gamekit::contract
