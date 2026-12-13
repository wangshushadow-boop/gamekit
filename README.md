# Game Kit

Game Kit 是面向个人开发者的引擎无关 C++20 游戏模块库。你可以从[模块目录](modules/README.md)挑选需要的能力，也可以运行 [Nautilus · 螺屿](games/nautilus/README.md)，体验多个模块如何在同一款游戏中协作。

## 快速开始

试运行 [Actor 实体管理模块](modules/runtime/actor/README.md)无需安装游戏引擎或准备美术资源。以下命令适用于已安装 Python 3、CMake 3.20+ 和 C++20 编译工具链的 Linux 或 WSL 环境，请在仓库根目录执行。

```sh
python3 tests/standalone/verify.py actor
```

脚本在临时工程中构建 Actor，运行核心测试、示例和基准。要换一个模块，把 `actor` 替换为对应的模块目录名。各模块所需的依赖见[独立接入说明](tests/standalone/README.md)。

## 文档导航

根目录 `docs/` 说明仓库的设计决策。具体接口、示例和操作步骤见各目录的 README。

| 想了解什么 | 从这里开始 |
| --- | --- |
| 各层负责什么、依赖指向哪里 | [总体架构](docs/architecture.md) |
| 新功能放在哪里、何时提取通用模块 | [项目演进与复用原则](docs/roadmap.md) |
| 如何组合多个模块完成一次操作 | [换装与交易](modules/integration/README.md) · [任务与奖励示例](tests/integration/quest_rewards/README.md) |
| 如何构建和验证仓库 | [本地依赖准备](scripts/local-dependencies.md) · [集成测试与压测](tests/README.md) |
| 如何运行网页示例或接入客户端 | [Three.js 示例](engines/threejs/examples/README.md) · [引擎适配](engines/README.md) |
| 如何修改和调试 Nautilus | [游戏设计](games/nautilus/docs/README.md) · [网页调试与配置工具](tools/config-editor/README.md) |
| 如何参与开发 | [仓库工作约定](AGENTS.md) |

仓库尚未指定开源许可证。第三方美术资源的来源与授权见[资源库](assets/README.md)。
