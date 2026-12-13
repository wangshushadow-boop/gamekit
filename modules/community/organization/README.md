# Organization 组织管理

`OrganizationManager` 管理组织的创建、解散、领导移交、成员职级和邀请。仅依赖 C++20 标准库。宿主提供组织编号、成员编号和职级规则，并根据当前成员职级决定资源权限。

## 使用

```cpp
#include "gamekit/organization/organization.hpp"

bool join_team() {
    using namespace gamekit::organization;
    constexpr RoleId captain = 1, crew = 2, officer = 3;
    OrganizationManager teams({captain, crew, {captain, crew, officer}});
    if (teams.create(100, 20) != Error::none ||
        teams.invite(20, 30) != Error::none ||
        teams.accept(30, 100) != Error::none) return false;
    const auto* member = teams.membership(30);
    return member && member->organization == 100 && member->role == crew;
}
```

`invite` 接收领导和受邀人编号，`accept` 接收受邀人和组织编号。每个管理器内，每人最多加入一个组织，未加入时最多持有一份待处理邀请。

## 临时队伍（Party）与公会

[示例](demo/main.cpp)用两个 `OrganizationManager` 分别管理公会和临时队伍。会长 20 邀请公会干部 30 组队，移交队长后离队，公会职级保持不变。示例随后单独恢复队伍快照。详见[状态约束与快照](docs/design.md)。

## 独立接入

复制本目录到宿主项目，通过 `add_subdirectory` 引入并链接 `gamekit::organization`。也可从仓库根目录独立运行。

```sh
cmake -S modules/community/organization -B build/isolated/organization -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/organization --config Release
ctest --test-dir build/isolated/organization -C Release --output-on-failure
build/isolated/organization/organization_demo
build/isolated/organization/organization_benchmark
```

多配置生成器将示例和基准程序放在构建目录的 `Release/` 下。基准创建 100 个组织，每个组织 100 名成员，连续执行 100 轮全员职级查询，核对领导命中数并报告每轮耗时的 p50、p95 和 p99，单位为微秒。
