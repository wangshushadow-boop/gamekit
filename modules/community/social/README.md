# Social 好友与屏蔽

仅依赖 C++20 标准库。每个 `SocialGraph` 管理一组玩家的关系。好友双方共享一条记录，申请和屏蔽区分方向。宿主负责玩家认证、可见性、通知和持久化。

```cpp
#include "gamekit/social/social.hpp"

bool make_friends() {
    gamekit::social::SocialGraph graph;
    if (!graph.request_friendship(7, 12)) return false;
    if (!graph.accept_request(12, 7)) return false;
    return graph.are_friends(7, 12) && graph.are_friends(12, 7);
}
```

接收人可调用 `reject_request(12, 7)` 拒绝申请。结为好友后，任一方可调用 `remove_friend` 解除关系。`block(12, 7)` 取消已有关系并阻止双方申请。`unblock(12, 7)` 只撤销玩家 12 的屏蔽。重复或冲突操作返回 `false`。见[设计与恢复约束](docs/design.md)和[示例](demo/main.cpp)。

## 独立接入

复制模块后通过 `add_subdirectory` 加入并链接 `gamekit::social`。在仓库根目录可直接运行以下命令。

```sh
cmake -S modules/community/social -B build/isolated/social -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/social --config Release
ctest --test-dir build/isolated/social -C Release --output-on-failure
build/isolated/social/social_demo
build/isolated/social/social_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准运行 100 轮，每轮 1,000 对玩家依次完成申请、接受、查询和解除，输出单轮 P50、P95 和 P99 耗时（毫秒）。当前只提供原生 C++ 接口。
