#pragma once

#include "types.hpp"

namespace gamekit::access_control {
// 成员关系由宿主按本次请求提供，不写入资源或快照。
struct AccessContext {
    SubjectId subject = 0;
    SubjectId organization = 0;
    PermissionMask organization_rights = 0;
};
}
