#include "gamekit/organization/organization.hpp"
#include <iostream>

int main() {
    using namespace gamekit::organization;
    constexpr RoleId captain = 1, crew = 2, officer = 3;
    OrganizationManager teams({captain, crew, {captain, crew, officer}});
    if (teams.create(100, 20) != Error::none ||
        teams.invite(20, 30) != Error::none ||
        teams.accept(30, 100) != Error::none ||
        teams.set_role(20, 30, officer) != Error::none) return 1;

    const auto saved = teams.capture();
    if (teams.transfer_leadership(20, 30) != Error::none || !teams.leader(30)) return 1;
    std::cout << "organization=" << teams.membership(30)->organization << " captain=30\n";
    return teams.restore(saved) && teams.leader(20) && teams.membership(30)->role == officer ? 0 : 1;
}
