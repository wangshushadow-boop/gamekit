#pragma once

#include "activation.hpp"
#include "grant.hpp"
#include "snapshot.hpp"
#include <optional>

namespace gamekit::ability {
class AbilitySet {
public:
    AbilitySet() = default;
    AbilitySet(const AbilitySet&) = delete;
    AbilitySet& operator=(const AbilitySet&) = delete;
    AbilitySet(AbilitySet&&) noexcept = default;
    AbilitySet& operator=(AbilitySet&&) noexcept = default;

    bool grant(const AbilityGrant& grant);
    [[nodiscard]] std::optional<AbilityDefinition> config(std::string_view id) const;
    [[nodiscard]] Error validate_config(const AbilityDefinition& definition) const noexcept;
    [[nodiscard]] Error apply_config(AbilityDefinition definition);
    bool revoke(std::string_view id, SourceId source);
    std::size_t revoke_by_source(SourceId source);

    bool contains(std::string_view id, SourceId source = 0) const noexcept;
    double cooldown_remaining(std::string_view id) const noexcept;
    std::uint32_t charges(std::string_view id) const noexcept;
    std::span<const AbilityInstance> instances() const noexcept { return state_.abilities; }

    Error can_activate(std::string_view id, const ActivationContext& context) const noexcept;
    [[nodiscard]] ActivationPlan prepare_activate(std::string_view id, const ActivationContext& context) const;
    [[nodiscard]] Error commit(const ActivationPlan& plan) noexcept;
    bool advance(double dt) noexcept;

    AbilitySnapshot capture() const { return state_; }
    bool restore(const AbilitySnapshot& snapshot);

private:
    const AbilityInstance* find(std::string_view id) const noexcept;
    AbilitySnapshot state_;
    mutable std::shared_ptr<const ActivationPlan::Token> token_;
};
}
