#pragma once

#include "types.hpp"
#include <cstddef>
#include <map>

namespace gamekit::access_control {
struct AccessRules {
    PermissionMask all = 0;
    PermissionMask public_rights = 0;
    PermissionMask grantable = 0;
    PermissionMask manage = 0;
    std::size_t max_grants = 0;
};

struct AccessPolicy {
    SubjectId owner = 0;
    SubjectId organization = 0;
    AccessScope scope = AccessScope::private_access;
    Revision revision = 1;
    std::map<SubjectId, PermissionMask> grants;
    bool operator==(const AccessPolicy&) const = default;
};
}
