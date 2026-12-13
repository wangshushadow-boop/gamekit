#pragma once

#include <cstdint>
#include <map>
#include <set>

namespace gamekit::organization {
using OrganizationId = std::uint64_t;
using MemberId = std::uint64_t;
using RoleId = std::uint32_t;

enum class Error { none, invalid_argument, duplicate, not_found, denied };

struct OrganizationRules {
    RoleId leader_role = 0;
    RoleId default_role = 0;
    std::set<RoleId> roles;
    bool operator==(const OrganizationRules&) const = default;
};

struct Membership {
    OrganizationId organization = 0;
    RoleId role = 0;
    bool operator==(const Membership&) const = default;
};

struct Invitation {
    OrganizationId organization = 0;
    bool operator==(const Invitation&) const = default;
};

struct OrganizationSnapshot {
    std::map<OrganizationId, MemberId> leaders;
    std::map<MemberId, Membership> members;
    std::map<MemberId, Invitation> invitations;
    bool operator==(const OrganizationSnapshot&) const = default;
};

class OrganizationManager {
public:
    explicit OrganizationManager(OrganizationRules rules);

    [[nodiscard]] OrganizationRules config() const { return rules_; }
    [[nodiscard]] Error validate_config(const OrganizationRules& rules) const noexcept;
    [[nodiscard]] Error apply_config(OrganizationRules rules) noexcept;

    [[nodiscard]] Error create(OrganizationId organization, MemberId leader);
    [[nodiscard]] Error disband(MemberId actor) noexcept;
    [[nodiscard]] Error transfer_leadership(MemberId actor, MemberId target) noexcept;
    [[nodiscard]] Error invite(MemberId actor, MemberId target);
    [[nodiscard]] Error accept(MemberId target, OrganizationId organization);
    [[nodiscard]] Error decline(MemberId target, OrganizationId organization) noexcept;
    [[nodiscard]] Error cancel_invitation(MemberId actor, MemberId target) noexcept;
    [[nodiscard]] Error leave(MemberId actor) noexcept;
    [[nodiscard]] Error remove_member(MemberId actor, MemberId target) noexcept;
    [[nodiscard]] Error set_role(MemberId actor, MemberId target, RoleId role) noexcept;

    bool contains(OrganizationId organization) const noexcept;
    bool leader(MemberId member) const noexcept;
    bool references(MemberId member) const noexcept;
    // 只读借用，调用方在下次修改前使用。
    const Membership* membership(MemberId member) const noexcept;
    const Invitation* invitation(MemberId member) const noexcept;
    OrganizationSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(OrganizationSnapshot snapshot);

private:
    Error check_target(MemberId actor, MemberId target) const noexcept;
    Error check_invitation(MemberId target, OrganizationId organization) const noexcept;
    OrganizationRules rules_;
    OrganizationSnapshot state_;
};
}
