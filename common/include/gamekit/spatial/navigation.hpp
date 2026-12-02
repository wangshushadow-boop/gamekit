#pragma once
#include "types.hpp"
namespace gamekit::spatial {
// 只约定一次局部移动请求；全局路径规划器可在相同边界扩展。
class Navigation {
public:
    virtual ~Navigation()=default;
    virtual NavigationResult move(const NavigationRequest&) const noexcept=0;
};
}
