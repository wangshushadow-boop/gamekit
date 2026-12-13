#include "gamekit/access_control/access_control.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::access_control;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr PermissionMask view = 1, use = 2, manage = 4, all = 7;
    constexpr AccessRules rules{all, view, view | use, manage, 1};
    const AccessContext owner{10}, member{11}, leader{10, 8, all};
    try {
        AccessControl invalid({all, manage, view, manage, 1});
        return 1;
    } catch (const std::invalid_argument&) {}

    AccessControl tuned({all, view, view, manage, 1});
    auto next = tuned.config();
    next.public_rights = manage;
    CHECK(tuned.validate_config(next) == Error::invalid_argument);
    CHECK(tuned.apply_config(next) == Error::invalid_argument && tuned.config().public_rights == view);
    CHECK(tuned.create(1, AccessScope::public_access, 10) == Error::none);
    CHECK(tuned.create(2, AccessScope::private_access, 10) == Error::none);
    CHECK(tuned.grant(2, owner, 1, 11, view) == Error::none);
    const auto before = tuned.capture();
    next = rules;
    next.public_rights = view | use;
    next.max_grants = 2;
    CHECK(tuned.validate_config(next) == Error::none && tuned.permissions(1, member) == view);
    CHECK(tuned.apply_config(next) == Error::none && tuned.capture() == before);
    CHECK(tuned.permissions(1, member) == (view | use) && tuned.permissions(2, member) == view);
    CHECK(tuned.grant(2, owner, 2, 12, use) == Error::none);

    const auto after = tuned.capture();
    next.max_grants = 1;
    CHECK(tuned.validate_config(next) == Error::full && tuned.apply_config(next) == Error::full);
    CHECK(tuned.config().max_grants == 2 && tuned.capture() == after);
    next = tuned.config();
    next.grantable = view;
    CHECK(tuned.validate_config(next) == Error::invalid_argument);
    CHECK(tuned.apply_config(next) == Error::invalid_argument);
    CHECK(tuned.config().grantable == (view | use) && tuned.capture() == after);

    AccessControl a(rules), b(rules);
    CHECK(a.create(0, AccessScope::private_access, 10) == Error::invalid_argument);
    CHECK(a.create(1, AccessScope::shared, 10, 8) == Error::invalid_argument);
    CHECK(a.create(1, AccessScope::private_access, 10) == Error::none);
    CHECK(a.create(1, AccessScope::public_access, 11) == Error::duplicate);
    CHECK(a.allows(1, owner, all) && !a.allows(1, owner, 0));
    CHECK(!a.permissions(1, member) && !a.permissions(2, owner) && !b.permissions(1, owner));
    CHECK(a.grant(1, owner, 1, 10, view) == Error::denied);
    CHECK(a.grant(1, owner, 1, 11, manage) == Error::invalid_argument);
    CHECK(a.grant(1, owner, 1, 11, view) == Error::none);
    CHECK(a.grant(1, member, 2, 12, view) == Error::denied);
    CHECK(a.grant(1, owner, 2, 12, view) == Error::full);
    CHECK(a.permissions(1, member) == view && !a.allows(1, member, view | use));
    CHECK(a.grant(1, owner, 2, 11, use) == Error::none && a.permissions(1, member) == use);
    const auto saved = a.capture();
    CHECK(a.touch(1, 3) == Error::none && a.revoke(1, owner, 3, 11) == Error::stale);
    CHECK(a.revoke(1, owner, 4, 11) == Error::none && !a.permissions(1, member));
    CHECK(b.restore(saved) && b.permissions(1, member) == use);
    CHECK(b.transfer_ownership(1, member, 3, 12) == Error::denied);
    CHECK(b.transfer_ownership(1, owner, 3, 12) == Error::none);
    CHECK(!b.permissions(1, owner) && !b.permissions(1, member) && b.permissions(1, {12}) == all);

    CHECK(a.restore(saved));
    CHECK(a.change_scope(1, owner, 3, AccessScope::public_access) == Error::none);
    CHECK(a.permissions(1, member) == view && !a.permissions(1, {}));
    CHECK(a.policy(1)->grants.empty() && a.check_grant(1, owner, 4) == Error::denied);
    CHECK(a.change_scope(1, owner, 4, AccessScope::public_access) == Error::none);
    CHECK(a.change_scope(1, {10, 8, view}, 4, AccessScope::shared) == Error::denied);
    CHECK(a.change_scope(1, leader, 4, AccessScope::shared) == Error::none);
    CHECK(!a.permissions(1, owner) && !a.permissions(1, {11, 9, all}));
    CHECK(a.permissions(1, {11, 8, view}) == view && a.permissions(1, {11, 8, use}) == use);
    CHECK(a.change_scope(1, leader, 5, AccessScope::private_access) == Error::denied);
    CHECK(a.transfer_ownership(1, leader, 5, 10) == Error::denied);

    const auto shared = a.capture();
    auto bad = shared;
    bad.policies.at(1).grants.emplace(11, view);
    CHECK(!a.restore(bad) && a.capture() == shared);
    bad = saved;
    bad.policies.at(1).grants.at(11) = manage;
    CHECK(!a.restore(bad) && a.capture() == shared);
    bad = saved;
    bad.policies.at(1).revision = std::numeric_limits<Revision>::max();
    CHECK(a.restore(bad) && a.touch(1, bad.policies.at(1).revision) == Error::stale);
    CHECK(a.remove(1, 3) == Error::stale && a.remove(1, bad.policies.at(1).revision) == Error::none);
    CHECK(!a.policy(1) && a.remove(1, 1) == Error::not_found);
}
