#pragma once

#include "context.hpp"
#include "snapshot.hpp"

namespace gamekit::access_control {
class AccessControl {
public:
    explicit AccessControl(AccessRules rules);

    [[nodiscard]] AccessRules config() const noexcept { return rules_; }
    [[nodiscard]] Error validate_config(const AccessRules& rules) const noexcept;
    [[nodiscard]] Error apply_config(AccessRules rules) noexcept;

    // 注册、注销和外部资源变更由持有资源的宿主调用。
    [[nodiscard]] Error create(ResourceId id, AccessScope scope, SubjectId owner, SubjectId organization = 0);
    [[nodiscard]] Error remove(ResourceId id, Revision expected) noexcept;
    [[nodiscard]] Error touch(ResourceId id, Revision expected) noexcept;
    const AccessPolicy* policy(ResourceId id) const noexcept;
    PermissionMask permissions(ResourceId id, AccessContext actor) const noexcept;
    bool allows(ResourceId id, AccessContext actor, PermissionMask required) const noexcept;

    Error check_revision(ResourceId id, Revision expected) const noexcept;
    Error check_grant(ResourceId id, AccessContext actor, Revision expected, SubjectId member = 0) const noexcept;
    Error check_scope(ResourceId id, AccessContext actor, Revision expected, AccessScope scope) const noexcept;
    [[nodiscard]] Error grant(ResourceId id, AccessContext actor, Revision expected, SubjectId member, PermissionMask rights);
    [[nodiscard]] Error revoke(ResourceId id, AccessContext actor, Revision expected, SubjectId member);
    [[nodiscard]] Error change_scope(ResourceId id, AccessContext actor, Revision expected, AccessScope scope) noexcept;
    [[nodiscard]] Error transfer_ownership(ResourceId id, AccessContext actor, Revision expected, SubjectId owner) noexcept;

    AccessSnapshot capture() const { return state_; }
    bool restore(AccessSnapshot snapshot);
    static bool valid(const AccessPolicy& policy, const AccessRules& rules) noexcept;

private:
    Error set_grant(ResourceId id, AccessContext actor, Revision expected, SubjectId member, PermissionMask rights);
    AccessRules rules_;
    AccessSnapshot state_;
};
}
