# AccessControl 资源访问控制

`AccessControl` 按资源编号维护所有者、访问范围、个人授权和修订号。宿主定义权限位，提供当前访问者及可信的组织成员信息。核心仅依赖 C++20 标准库。

## 使用

```cpp
#include "gamekit/access_control/access_control.hpp"

bool share_storage() {
    using namespace gamekit::access_control;
    constexpr PermissionMask view = 1, deposit = 2, manage = 4;
    AccessControl access({view | deposit | manage, view, view | deposit, manage, 32});
    const AccessContext owner{10}, visitor{20};
    if (access.create(1, AccessScope::private_access, owner.subject) != Error::none) return false;
    if (access.grant(1, owner, 1, visitor.subject, view | deposit) != Error::none) return false;
    return access.allows(1, visitor, view | deposit);
}
```

`permissions` 返回有效权限。`allows` 要求包含全部指定权限位。`grant` 替换指定成员的授权，`revoke` 撤销授权。客户端可依据只读策略中的修订号提交修改，宿主须在执行操作时重新提供可信身份。见[完整示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

将 `modules/community/access_control/` 复制到宿主工程，用 `add_subdirectory` 加入构建，链接 `gamekit::access_control`。在仓库根目录可单独构建。

```sh
cmake -S examples/standalone -B build/isolated/access_control -DMODULE=access_control -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/access_control --config Release
ctest --test-dir build/isolated/access_control -C Release --output-on-failure
build/isolated/access_control/access_control/access_control_benchmark
```

多配置生成器的可执行文件位于 `access_control/Release/`。基准对一万个资源各执行一百次权限查询，核对允许次数并报告耗时。测试及基准源码均位于 `tests/`。
