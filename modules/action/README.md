# Action

引擎无关 C++20 轻量动作控制模块。提供标签准入、互斥组内权威动作生命周期、取消窗口和优先级单槽缓冲。模块不依赖 Character、Combat、Godot 或 Three.js，不负责技能伤害、移动积分、动画或按键识别。

- 公共接口：`include/gamekit/action/action_controller.hpp`
- 独立测试：`tests/action_test.cpp`，CTest 名称 `action.core`
- [详细设计](docs/design.md)
- 首个真实接入：Nautilus；玩法 YAML 位于游戏项目而非通用模块。

本版为 header-only 接口库，未增加独立 C ABI：最终游戏通过既有游戏 C ABI 向适配层公开命令及快照。
