#pragma once
#include "gamekit/organization/organization.hpp"
#include "nautilus/nautilus_api.h"
#include <memory>

namespace nautilus {
using gamekit::organization::OrganizationManager;
using OrganizationView = std::shared_ptr<const OrganizationManager>;

// Nautilus 可以为普通成员指定任意非空资产权限组合。领导职级单列，
// 即使授予成员全部资产权限，也不会授予邀请或移除成员的资格。
inline constexpr gamekit::organization::RoleId leader_role = NAUTILUS_ASSET_ALL + 1;
inline gamekit::organization::OrganizationRules organization_rules(){
    gamekit::organization::OrganizationRules rules;
    rules.leader_role=leader_role;
    rules.default_role=NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_DEPOSIT|NAUTILUS_ASSET_USE|NAUTILUS_ASSET_CLAIM;
    for(uint32_t role=1;role<=NAUTILUS_ASSET_ALL;++role)rules.roles.insert(role);
    rules.roles.insert(leader_role);
    return rules;
}

inline uint32_t asset_rights(gamekit::organization::RoleId role)noexcept{
    return role==leader_role?static_cast<uint32_t>(NAUTILUS_ASSET_ALL):role;
}
}
