#include "gamekit/organization/organization.hpp"
#include <stdexcept>
#include <utility>

namespace gamekit::organization {
OrganizationManager::OrganizationManager(OrganizationRules rules) : rules_(std::move(rules)) {
    if (validate_config(rules_) != Error::none) throw std::invalid_argument("非法组织职级");
}

Error OrganizationManager::validate_config(const OrganizationRules& rules) const noexcept {
    if (rules.leader_role == rules.default_role || rules.roles.contains(0) ||
        !rules.roles.contains(rules.leader_role) || !rules.roles.contains(rules.default_role))
        return Error::invalid_argument;

    // 每个组织已有一名领导，更新规则不能改变其身份或废除在用职级。
    if (!state_.leaders.empty() && rules.leader_role != rules_.leader_role) return Error::invalid_argument;
    for (const auto& [id, member] : state_.members) {
        if (!rules.roles.contains(member.role)) return Error::invalid_argument;
    }
    return Error::none;
}

Error OrganizationManager::apply_config(OrganizationRules rules) noexcept {
    if (auto e = validate_config(rules); e != Error::none) return e;
    rules_ = std::move(rules);
    return Error::none;
}

const Membership* OrganizationManager::membership(MemberId member) const noexcept {
    const auto it = state_.members.find(member);
    return it == state_.members.end() ? nullptr : &it->second;
}

const Invitation* OrganizationManager::invitation(MemberId member) const noexcept {
    const auto it = state_.invitations.find(member);
    return it == state_.invitations.end() ? nullptr : &it->second;
}

bool OrganizationManager::contains(OrganizationId organization) const noexcept {
    return state_.leaders.contains(organization);
}

bool OrganizationManager::leader(MemberId member) const noexcept {
    const auto* m = membership(member);
    return m && m->role == rules_.leader_role;
}

bool OrganizationManager::references(MemberId member) const noexcept {
    return state_.members.contains(member) || state_.invitations.contains(member);
}

Error OrganizationManager::create(OrganizationId organization, MemberId leader) {
    if (!organization || !leader) return Error::invalid_argument;
    if (membership(leader)) return Error::duplicate;
    const auto [it, inserted] = state_.leaders.emplace(organization, leader);
    if (!inserted) return Error::duplicate;
    try {
        state_.members.emplace(leader, Membership{organization, rules_.leader_role});
    } catch (...) {
        // 成员分配失败时不能留下无领导的组织。
        state_.leaders.erase(it);
        throw;
    }
    state_.invitations.erase(leader);
    return Error::none;
}

Error OrganizationManager::disband(MemberId actor) noexcept {
    if (!actor) return Error::invalid_argument;
    if (!leader(actor)) return Error::denied;
    const auto organization = membership(actor)->organization;
    const auto belongs = [organization](const auto& entry) { return entry.second.organization == organization; };
    std::erase_if(state_.members, belongs);
    std::erase_if(state_.invitations, belongs);
    state_.leaders.erase(organization);
    return Error::none;
}

Error OrganizationManager::check_target(MemberId actor, MemberId target) const noexcept {
    if (!actor || !target) return Error::invalid_argument;
    const auto* manager = membership(actor);
    if (actor == target || !manager || manager->role != rules_.leader_role) return Error::denied;
    const auto* member = membership(target);
    if (!member) return Error::not_found;
    return manager->organization == member->organization ? Error::none : Error::denied;
}

Error OrganizationManager::transfer_leadership(MemberId actor, MemberId target) noexcept {
    if (auto e = check_target(actor, target); e != Error::none) return e;
    auto& current = state_.members.at(actor);
    current.role = rules_.default_role;
    state_.members.at(target).role = rules_.leader_role;
    state_.leaders.at(current.organization) = target;
    return Error::none;
}

Error OrganizationManager::invite(MemberId actor, MemberId target) {
    if (!actor || !target) return Error::invalid_argument;
    if (!leader(actor)) return Error::denied;
    if (references(target)) return Error::duplicate;
    state_.invitations.emplace(target, Invitation{membership(actor)->organization});
    return Error::none;
}

Error OrganizationManager::check_invitation(MemberId target, OrganizationId organization) const noexcept {
    if (!target || !organization) return Error::invalid_argument;
    const auto* pending = invitation(target);
    if (!pending) return Error::not_found;
    return pending->organization == organization ? Error::none : Error::denied;
}

Error OrganizationManager::accept(MemberId target, OrganizationId organization) {
    if (auto e = check_invitation(target, organization); e != Error::none) return e;
    state_.members.emplace(target, Membership{organization, rules_.default_role});
    state_.invitations.erase(target);
    return Error::none;
}

Error OrganizationManager::decline(MemberId target, OrganizationId organization) noexcept {
    if (auto e = check_invitation(target, organization); e != Error::none) return e;
    state_.invitations.erase(target);
    return Error::none;
}

Error OrganizationManager::cancel_invitation(MemberId actor, MemberId target) noexcept {
    if (!actor || !target) return Error::invalid_argument;
    if (!leader(actor)) return Error::denied;
    return decline(target, membership(actor)->organization);
}

Error OrganizationManager::leave(MemberId actor) noexcept {
    if (!actor) return Error::invalid_argument;
    if (leader(actor)) return Error::denied;
    return state_.members.erase(actor) ? Error::none : Error::not_found;
}

Error OrganizationManager::remove_member(MemberId actor, MemberId target) noexcept {
    if (auto e = check_target(actor, target); e != Error::none) return e;
    state_.members.erase(target);
    return Error::none;
}

Error OrganizationManager::set_role(MemberId actor, MemberId target, RoleId role) noexcept {
    if (!rules_.roles.contains(role)) return Error::invalid_argument;
    if (role == rules_.leader_role) return Error::denied;
    if (auto e = check_target(actor, target); e != Error::none) return e;
    state_.members.at(target).role = role;
    return Error::none;
}

bool OrganizationManager::restore(OrganizationSnapshot snapshot) {
    // 既要确保每个组织有领导，也要拒绝额外的领导职级。
    for (const auto& [organization, leader] : snapshot.leaders) {
        const auto it = snapshot.members.find(leader);
        if (!organization || !leader || it == snapshot.members.end() ||
            it->second != Membership{organization, rules_.leader_role}) return false;
    }
    for (const auto& [member, m] : snapshot.members) {
        const auto it = snapshot.leaders.find(m.organization);
        if (!member || it == snapshot.leaders.end() || !rules_.roles.contains(m.role) ||
            (m.role == rules_.leader_role) != (it->second == member)) return false;
    }
    for (const auto& [target, pending] : snapshot.invitations) {
        if (!target || snapshot.members.contains(target) || !snapshot.leaders.contains(pending.organization))
            return false;
    }
    state_ = std::move(snapshot);
    return true;
}
}
