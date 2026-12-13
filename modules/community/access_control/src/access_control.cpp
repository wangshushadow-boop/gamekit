#include "gamekit/access_control/access_control.hpp"
#include <limits>
#include <stdexcept>
#include <utility>

namespace gamekit::access_control {
namespace {
bool valid_rules(const AccessRules& rules) noexcept {
    return access_control::allows(rules.all, rules.manage) &&
           !((rules.public_rights | rules.grantable) & (~rules.all | rules.manage));
}

bool known(AccessScope scope) noexcept {
    return scope == AccessScope::public_access || scope == AccessScope::private_access ||
           scope == AccessScope::shared;
}
}

AccessControl::AccessControl(AccessRules rules) : rules_(rules) {
    if (!valid_rules(rules)) throw std::invalid_argument("非法权限掩码");
}

Error AccessControl::validate_config(const AccessRules& rules) const noexcept {
    if (!valid_rules(rules)) return Error::invalid_argument;
    // 旧授权必须原样合法，不能隐式裁剪或转为管理权限。
    for (const auto& [id, policy] : state_.policies) {
        if (policy.grants.size() > rules.max_grants) return Error::full;
        if (!valid(policy, rules)) return Error::invalid_argument;
    }
    return Error::none;
}

Error AccessControl::apply_config(AccessRules rules) noexcept {
    if (auto e = validate_config(rules); e != Error::none) return e;
    rules_ = rules;
    return Error::none;
}

bool AccessControl::valid(const AccessPolicy& p, const AccessRules& rules) noexcept {
    if (!valid_rules(rules) || !known(p.scope) || !p.revision || p.grants.size() > rules.max_grants)
        return false;
    if (p.scope == AccessScope::shared ? (!p.organization || p.owner) : (!p.owner || p.organization))
        return false;
    if (p.scope != AccessScope::private_access && !p.grants.empty()) return false;
    for (const auto& [member, rights] : p.grants) {
        if (!member || member == p.owner || !access_control::allows(rules.grantable, rights)) return false;
    }
    return true;
}

Error AccessControl::create(ResourceId id, AccessScope scope, SubjectId owner, SubjectId organization) {
    AccessPolicy p{owner, organization, scope, 1, {}};
    if (!id || !valid(p, rules_)) return Error::invalid_argument;
    return state_.policies.emplace(id, std::move(p)).second ? Error::none : Error::duplicate;
}

const AccessPolicy* AccessControl::policy(ResourceId id) const noexcept {
    const auto it = state_.policies.find(id);
    return it == state_.policies.end() ? nullptr : &it->second;
}

PermissionMask AccessControl::permissions(ResourceId id, AccessContext actor) const noexcept {
    const auto* p = policy(id);
    if (!actor.subject || !p) return 0;
    if (p->scope == AccessScope::shared)
        return actor.organization == p->organization ? actor.organization_rights & rules_.all : 0;
    if (actor.subject == p->owner) return rules_.all;
    if (p->scope == AccessScope::public_access) return rules_.public_rights;
    const auto it = p->grants.find(actor.subject);
    return it == p->grants.end() ? 0 : it->second;
}

bool AccessControl::allows(ResourceId id, AccessContext actor, PermissionMask required) const noexcept {
    return access_control::allows(permissions(id, actor), required);
}

Error AccessControl::check_revision(ResourceId id, Revision expected) const noexcept {
    const auto* p = policy(id);
    if (!p) return Error::not_found;
    if (p->revision != expected || expected == std::numeric_limits<Revision>::max()) return Error::stale;
    return Error::none;
}

Error AccessControl::remove(ResourceId id, Revision expected) noexcept {
    auto it = state_.policies.find(id);
    if (it == state_.policies.end()) return Error::not_found;
    if (it->second.revision != expected) return Error::stale;
    state_.policies.erase(it);
    return Error::none;
}

Error AccessControl::touch(ResourceId id, Revision expected) noexcept {
    if (auto e = check_revision(id, expected); e != Error::none) return e;
    ++state_.policies.at(id).revision;
    return Error::none;
}

Error AccessControl::check_grant(ResourceId id, AccessContext actor, Revision expected, SubjectId member) const noexcept {
    const auto* p = policy(id);
    if (!p) return Error::not_found;
    if (p->scope != AccessScope::private_access || member == p->owner || !allows(id, actor, rules_.manage)) return Error::denied;
    return check_revision(id, expected);
}

Error AccessControl::set_grant(ResourceId id, AccessContext actor, Revision expected, SubjectId member,
                               PermissionMask rights) {
    if (!member || (rights & ~rules_.grantable)) return Error::invalid_argument;
    if (auto e = check_grant(id, actor, expected, member); e != Error::none) return e;
    auto& p = state_.policies.at(id);
    if (!rights) {
        p.grants.erase(member);
    } else {
        if (p.grants.size() >= rules_.max_grants && !p.grants.contains(member)) return Error::full;
        p.grants.insert_or_assign(member, rights);
    }
    ++p.revision;
    return Error::none;
}

Error AccessControl::grant(ResourceId id, AccessContext actor, Revision expected, SubjectId member,
                           PermissionMask rights) {
    if (!rights) return Error::invalid_argument;
    return set_grant(id, actor, expected, member, rights);
}

Error AccessControl::revoke(ResourceId id, AccessContext actor, Revision expected, SubjectId member) {
    return set_grant(id, actor, expected, member, 0);
}

Error AccessControl::check_scope(ResourceId id, AccessContext actor, Revision expected, AccessScope scope) const noexcept {
    if (!known(scope)) return Error::invalid_argument;
    const auto* p = policy(id);
    if (!p) return Error::not_found;
    if (!allows(id, actor, rules_.manage)) return Error::denied;
    if (auto e = check_revision(id, expected); e != Error::none) return e;
    if (p->scope == scope) return Error::none;
    // 不能通过切换公开范围隐式取得组织资产的所有权。
    if (p->scope == AccessScope::shared) return Error::denied;
    if (scope == AccessScope::shared &&
        (!actor.organization || !access_control::allows(actor.organization_rights, rules_.manage)))
        return Error::denied;
    return Error::none;
}

Error AccessControl::change_scope(ResourceId id, AccessContext actor, Revision expected, AccessScope scope) noexcept {
    if (auto e = check_scope(id, actor, expected, scope); e != Error::none) return e;
    auto& p = state_.policies.at(id);
    if (p.scope == scope) return Error::none;
    if (scope == AccessScope::shared) {
        p.organization = actor.organization;
        p.owner = 0;
    }
    p.scope = scope;
    p.grants.clear();
    ++p.revision;
    return Error::none;
}

Error AccessControl::transfer_ownership(ResourceId id, AccessContext actor, Revision expected, SubjectId owner) noexcept {
    if (!owner) return Error::invalid_argument;
    if (auto e = check_revision(id, expected); e != Error::none) return e;
    auto& p = state_.policies.at(id);
    if (p.owner != actor.subject || !actor.subject) return Error::denied;
    if (p.owner == owner) return Error::none;
    p.owner = owner;
    p.grants.clear();
    ++p.revision;
    return Error::none;
}

bool AccessControl::restore(AccessSnapshot snapshot) {
    for (const auto& [id, p] : snapshot.policies)
        if (!id || !valid(p, rules_)) return false;
    state_.policies.swap(snapshot.policies);
    return true;
}
}
