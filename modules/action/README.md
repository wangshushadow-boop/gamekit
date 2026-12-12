# Action

引擎无关 C++20 轻量动作控制模块。提供标签准入、多组互斥和快照恢复、取消窗口和优先级单槽缓冲。模块不依赖 Character、Combat、Godot 或 Three.js，不负责技能伤害、移动积分、动画或按键识别。

用 `capture()` 保存时间线或动作组，用 `restore(snapshot)` 恢复。组内单条时间线只能 `rewind`，避免绕过组间互斥检查。

- 公共接口：`include/gamekit/action/action_controller.hpp`
- 独立测试：`tests/action_test.cpp`，CTest 名称 `action.core`
- [详细设计](docs/design.md)
- Nautilus 的动作规则由游戏 YAML 提供。

本版为 header-only 接口库，未增加独立 C ABI：最终游戏通过既有游戏 C ABI 向适配层公开命令及快照。
