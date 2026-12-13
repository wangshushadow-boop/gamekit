#include "gamekit/organization/organization.hpp"
#include <iostream>

int main() {
    using namespace gamekit::organization;
    constexpr RoleId master = 1, member = 2, officer = 3;
    OrganizationManager guilds({master, member, {master, member, officer}});
    if (guilds.create(100, 20) != Error::none ||
        guilds.invite(20, 30) != Error::none ||
        guilds.accept(30, 100) != Error::none ||
        guilds.set_role(20, 30, officer) != Error::none) return 1;
    const auto guild = guilds.capture();

    constexpr RoleId captain = 1, crew = 2;
    OrganizationManager parties({captain, crew, {captain, crew}});
    if (parties.create(200, 20) != Error::none ||
        parties.invite(20, 30) != Error::none ||
        parties.accept(30, 200) != Error::none) return 1;
    const auto saved = parties.capture();
    if (parties.transfer_leadership(20, 30) != Error::none ||
        parties.leave(20) != Error::none || !parties.leader(30) ||
        guilds.capture() != guild) return 1;
    std::cout << "guild=100 master=20 party=200 captain=30\n";
    return parties.restore(saved) && parties.leader(20) && guilds.capture() == guild ? 0 : 1;
}
