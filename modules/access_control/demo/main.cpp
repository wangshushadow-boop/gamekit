#include "gamekit/access_control/access_control.hpp"
#include <iostream>

int main() {
    using namespace gamekit::access_control;
    constexpr PermissionMask view = 1, deposit = 2, manage = 4;
    AccessControl access({view | deposit | manage, view, view | deposit, manage, 32});
    const AccessContext owner{10}, visitor{20};
    if (access.create(1, AccessScope::private_access, owner.subject) != Error::none) return 1;
    if (access.grant(1, owner, 1, visitor.subject, view | deposit) != Error::none) return 1;
    if (!access.allows(1, visitor, view | deposit) || access.allows(1, visitor, manage)) return 1;
    std::cout << "visitor rights=" << access.permissions(1, visitor) << '\n';
    if (access.revoke(1, owner, 2, visitor.subject) != Error::none) return 1;
    return access.permissions(1, visitor) == 0 ? 0 : 1;
}
