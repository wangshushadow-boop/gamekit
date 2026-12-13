#include "gamekit/organization/organization.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::organization;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

static int temporary_party() {
    OrganizationManager guilds({9, 5, {9, 5}});
    OrganizationManager parties({1, 2, {1, 2}});
    CHECK(guilds.create(10, 1) == Error::none);
    CHECK(guilds.invite(1, 2) == Error::none && guilds.accept(2, 10) == Error::none);
    CHECK(guilds.invite(1, 3) == Error::none);
    const auto guild = guilds.capture();

    // 队伍与公会编号相同，会长入队后仍需由队长授权。
    CHECK(parties.create(10, 2) == Error::none);
    CHECK(parties.invite(2, 1) == Error::none && parties.accept(1, 10) == Error::none);
    CHECK(parties.invite(2, 3) == Error::none);
    CHECK(guilds.capture() == guild && guilds.leader(1) && !parties.leader(1));
    const auto party = parties.capture();
    CHECK(parties.invite(1, 4) == Error::denied && parties.capture() == party);
    CHECK(parties.transfer_leadership(2, 3) == Error::not_found && parties.capture() == party);
    CHECK(parties.leave(2) == Error::denied && parties.capture() == party);
    // 公会职级不在队伍规则内，恢复失败须保留队伍。
    CHECK(!parties.restore(guild) && parties.capture() == party);

    CHECK(parties.transfer_leadership(2, 1) == Error::none && parties.leader(1));
    CHECK(parties.leave(2) == Error::none && !parties.references(2));
    CHECK(parties.accept(3, 10) == Error::none && guilds.capture() == guild);
    CHECK(parties.disband(1) == Error::none && parties.capture() == OrganizationSnapshot{});
    CHECK(parties.restore(party) && parties.capture() == party && guilds.capture() == guild);
    return 0;
}

static int update_roles() {
    OrganizationManager teams({1, 2, {1, 2}});
    CHECK(teams.create(10, 7) == Error::none);
    CHECK(teams.invite(7, 8) == Error::none && teams.accept(8, 10) == Error::none);
    CHECK(teams.invite(7, 9) == Error::none);
    const auto before = teams.capture();
    auto next = teams.config();
    next.roles.insert(3);
    next.default_role = 3;
    CHECK(teams.validate_config(next) == Error::none && teams.config().default_role == 2);
    CHECK(teams.apply_config(next) == Error::none && teams.capture() == before);

    // 拒绝非法默认职级、移除在用职级和改变现有领导的身份。
    for (const auto& bad : {OrganizationRules{1, 1, {1, 2, 3}}, OrganizationRules{1, 3, {1, 3}},
                            OrganizationRules{2, 3, {1, 2, 3}}}) {
        CHECK(teams.validate_config(bad) == Error::invalid_argument);
        CHECK(teams.apply_config(bad) == Error::invalid_argument);
        CHECK(teams.config() == next && teams.capture() == before);
    }
    CHECK(teams.accept(9, 10) == Error::none && teams.membership(9)->role == 3);
    CHECK(teams.transfer_leadership(7, 8) == Error::none && teams.membership(7)->role == 3);
    CHECK(teams.apply_config({1, 3, {1, 3}}) == Error::none);
    CHECK(teams.set_role(8, 7, 2) == Error::invalid_argument);
    CHECK(teams.disband(8) == Error::none);
    CHECK(teams.apply_config({2, 3, {2, 3}}) == Error::none);
    CHECK(teams.create(20, 7) == Error::none && teams.membership(7)->role == 2);
    return 0;
}

int main() {
    CHECK(temporary_party() == 0);
    CHECK(update_roles() == 0);
    const OrganizationRules rules{9, 2, {2, 5, 9}};
    for (const auto& bad : {OrganizationRules{2, 2, {2}}, OrganizationRules{9, 2, {0, 2, 9}},
                            OrganizationRules{9, 2, {2}}, OrganizationRules{9, 2, {9}}}) {
        try {
            OrganizationManager invalid(bad);
            return 1;
        } catch (const std::invalid_argument&) {}
    }

    OrganizationManager a(rules);
    constexpr auto other = std::numeric_limits<OrganizationId>::max();
    CHECK(a.create(0, 1) == Error::invalid_argument);
    CHECK(a.create(10, 0) == Error::invalid_argument);
    CHECK(a.create(10, 1) == Error::none);
    CHECK(a.create(10, 2) == Error::duplicate && a.create(20, 1) == Error::duplicate);
    CHECK(a.invite(1, 10) == Error::none && a.references(10));
    // 组织编号与成员编号同值时，创建新组织仅清除创建者自己的邀请。
    CHECK(a.create(other, 10) == Error::none && !a.invitation(10));
    CHECK(a.leader(10) && a.membership(10)->organization == other && !a.leader(other));
    CHECK(a.invite(1, 0) == Error::invalid_argument && a.invite(1, 10) == Error::duplicate);
    CHECK(a.invite(1, 2) == Error::none && a.invitation(2)->organization == 10);
    const auto pending = a.capture();
    CHECK(a.invite(10, 2) == Error::duplicate && a.invite(1, 2) == Error::duplicate);
    CHECK(a.accept(2, other) == Error::denied && a.decline(2, other) == Error::denied);
    CHECK(a.cancel_invitation(10, 2) == Error::denied && a.capture() == pending);
    CHECK(a.decline(2, 10) == Error::none && !a.references(2));
    CHECK(a.decline(2, 10) == Error::not_found);
    CHECK(a.invite(1, 2) == Error::none && a.cancel_invitation(1, 2) == Error::none);
    CHECK(a.cancel_invitation(1, 2) == Error::not_found);
    CHECK(a.invite(1, 2) == Error::none && a.accept(2, 10) == Error::none);
    CHECK(a.accept(2, 10) == Error::not_found && !a.invitation(2));
    CHECK(a.membership(2)->role == 2 && a.set_role(1, 2, 5) == Error::none);
    CHECK(a.membership(2)->role == 5 && a.invite(1, 3) == Error::none);
    const auto saved = a.capture();
    CHECK(a.leave(1) == Error::denied && a.disband(2) == Error::denied);
    CHECK(a.set_role(1, 2, 9) == Error::denied && a.set_role(1, 2, 3) == Error::invalid_argument);
    CHECK(a.set_role(1, 1, 5) == Error::denied && a.set_role(10, 2, 5) == Error::denied);
    CHECK(a.invite(2, 4) == Error::denied && a.cancel_invitation(2, 3) == Error::denied);
    CHECK(a.remove_member(1, 1) == Error::denied && a.remove_member(10, 2) == Error::denied);
    CHECK(a.transfer_leadership(2, 1) == Error::denied && a.transfer_leadership(1, 1) == Error::denied);
    CHECK(a.transfer_leadership(1, 10) == Error::denied && a.transfer_leadership(1, 3) == Error::not_found);
    CHECK(a.capture() == saved);

    auto b = a;
    CHECK(b.transfer_leadership(1, 2) == Error::none && b.leader(2) && !b.leader(1));
    CHECK(b.membership(1)->role == 2 && b.capture().leaders.at(10) == 2);
    CHECK(b.accept(3, 10) == Error::none && b.leave(1) == Error::none);
    CHECK(b.leave(1) == Error::not_found && b.remove_member(2, 3) == Error::none);
    CHECK(b.remove_member(2, 3) == Error::not_found && !b.references(3));
    CHECK(b.invite(10, other) == Error::none && b.invite(2, 4) == Error::none);
    CHECK(b.disband(2) == Error::none && !b.contains(10) && !b.references(2) && !b.references(4));
    CHECK(b.contains(other) && b.leader(10) && b.invitation(other)->organization == other);
    CHECK(a.capture() == saved && b.restore(saved) && b.capture() == saved);

    // 每次只破坏一条约束，失败后原管理器必须仍可使用。
    const auto rejected = [&](auto corrupt) {
        auto bad = saved;
        corrupt(bad);
        return !b.restore(bad) && b.capture() == saved;
    };
    CHECK(rejected([](auto& s) { s.leaders.clear(); }));
    CHECK(rejected([](auto& s) { s.members.erase(1); }));
    CHECK(rejected([](auto& s) { s.leaders.at(10) = 10; }));
    CHECK(rejected([](auto& s) { s.members.at(1).role = 5; }));
    CHECK(rejected([](auto& s) { s.members.at(2).role = 9; }));
    CHECK(rejected([](auto& s) { s.members.at(2).role = 7; }));
    CHECK(rejected([](auto& s) { s.members.at(2).organization = 20; }));
    CHECK(rejected([](auto& s) { s.members[0] = {10, 2}; }));
    CHECK(rejected([](auto& s) { s.leaders[0] = 7; s.members[7] = {0, 9}; }));
    CHECK(rejected([](auto& s) { s.invitations[0] = {10}; }));
    CHECK(rejected([](auto& s) { s.invitations[2] = {10}; }));
    CHECK(rejected([](auto& s) { s.invitations[3] = {20}; }));
    CHECK(b.disband(1) == Error::none && !b.references(2) && !b.references(3));
    CHECK(b.restore({}) && b.capture() == OrganizationSnapshot{});
}
