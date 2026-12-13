#include "gamekit/contract/contract.hpp"
#include <stdexcept>
#include <utility>

namespace gamekit::contract {

Contract::Contract(Terms terms) : state_{terms, terms.issued_at, {}} {
    if (!terms.id || !terms.issuer || !terms.contractor || terms.issuer == terms.contractor ||
        !terms.required || terms.issued_at >= terms.due_at)
        throw std::invalid_argument("invalid contract terms");
}

bool Contract::validate_config(const ContractConfig& candidate) const noexcept {
    // 调参不能替代交付或推进触发终态，也不能改写已结案的条款。
    if (status() != Status::active) return candidate == config();
    return candidate.required > delivered_ && candidate.due_at > state_.now;
}

bool Contract::apply_config(ContractConfig candidate) noexcept {
    if (!validate_config(candidate)) return false;
    state_.terms.required = candidate.required;
    state_.terms.due_at = candidate.due_at;
    return true;
}

Status Contract::status() const noexcept {
    // 已履约的委托越过截止刻度后仍然有效。
    if (delivered_ == state_.terms.required) return Status::fulfilled;
    return state_.now >= state_.terms.due_at ? Status::breached : Status::active;
}

AdvanceResult Contract::advance(Tick now) noexcept {
    if (now < state_.now) return AdvanceResult::rejected;
    const bool breached = status() == Status::active && now >= state_.terms.due_at;
    state_.now = now;
    return breached ? AdvanceResult::breached : AdvanceResult::accepted;
}

DeliveryResult Contract::deliver(PartyId contractor, DeliveryId id, std::uint64_t quantity) {
    if (contractor != state_.terms.contractor || !id || !quantity) return DeliveryResult::rejected;
    // 终态也可重查已确认的回执，同号改量视为冲突。
    const auto it = state_.receipts.find(id);
    if (it != state_.receipts.end())
        return it->second.quantity == quantity ? DeliveryResult::duplicate : DeliveryResult::rejected;
    if (status() != Status::active || quantity > state_.terms.required - delivered_)
        return DeliveryResult::rejected;
    state_.receipts.emplace(id, Receipt{quantity, state_.now});
    delivered_ += quantity;
    return delivered_ == state_.terms.required ? DeliveryResult::fulfilled : DeliveryResult::accepted;
}

bool Contract::restore(ContractSnapshot snapshot) {
    const auto& terms = state_.terms;
    if (snapshot.terms != terms || snapshot.now < terms.issued_at) return false;
    std::uint64_t total = 0;
    for (const auto& [id, receipt] : snapshot.receipts) {
        if (!id || !receipt.quantity || receipt.quantity > terms.required - total ||
            receipt.tick < terms.issued_at || receipt.tick > snapshot.now || receipt.tick >= terms.due_at)
            return false;
        total += receipt.quantity;
    }
    state_ = std::move(snapshot);
    delivered_ = total;
    return true;
}

} // namespace gamekit::contract
