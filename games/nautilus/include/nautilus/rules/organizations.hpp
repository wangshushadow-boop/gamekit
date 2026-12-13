#pragma once
#include "gamekit/organization/organization.hpp"
#include "nautilus/nautilus_api.h"
#include "nautilus/rules/config_document.hpp"
#include <memory>
#include <stdexcept>

namespace nautilus {
using gamekit::organization::OrganizationManager;
using OrganizationView = std::shared_ptr<const OrganizationManager>;

// Nautilus 可以为普通成员指定任意非空资产权限组合。领导职级单列，
// 即使授予成员全部资产权限，也不会授予邀请或移除成员的资格。
inline constexpr gamekit::organization::RoleId leader_role = NAUTILUS_ASSET_ALL + 1;
inline gamekit::organization::OrganizationRules organization_rules(const std::filesystem::path& root){
    const auto node=load_section(root,"community.organization");
    if(!node.IsMap()||node.size()!=1||!node["default_role"].IsScalar()||node["default_role"].Tag()!="?")
        throw std::invalid_argument("组织规则必须且只能包含整数 default_role");
    gamekit::organization::OrganizationRules rules;
    rules.leader_role=leader_role;
    rules.default_role=node["default_role"].as<gamekit::organization::RoleId>();
    for(uint32_t role=1;role<=NAUTILUS_ASSET_ALL;++role)rules.roles.insert(role);
    rules.roles.insert(leader_role);
    return rules;
}

inline OrganizationView prepare_organizations(const std::filesystem::path& root,const OrganizationManager& current){
    // 在副本上校验并应用规则，保留成员职级和待处理邀请，发布前不修改场景使用的快照。
    auto candidate=std::make_shared<OrganizationManager>(current);
    if(candidate->apply_config(organization_rules(root))!=gamekit::organization::Error::none)
        throw std::invalid_argument("组织默认职级必须是非空资产权限组合");
    return candidate;
}

inline uint32_t asset_rights(gamekit::organization::RoleId role)noexcept{
    return role==leader_role?static_cast<uint32_t>(NAUTILUS_ASSET_ALL):role;
}
}
