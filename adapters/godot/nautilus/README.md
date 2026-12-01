# Nautilus Godot 原生首版

Godot 4.4 / Linux x86_64。保持 modules/、games/、Three.js 原样，仅通过现有 C ABI 调用。GDExtension 只转换快照与命令；Godot 负责输入、球面 Mesh、相机、占位模型及 UI。碰撞、资源冷却、角色生命、交易、建造、星球旅行和存档仍由 C++ 决定。

## 手动准备依赖

需要 Godot 4.4.x 标准版（非 Mono）、C++20、CMake、Python 3、yaml-cpp 0.7+ 和本地 godot-cpp 4.4。Ubuntu 示例：

```bash
sudo apt install build-essential cmake python3 libyaml-cpp-dev
git clone --depth 1 --branch godot-4.4-stable https://github.com/godotengine/godot-cpp.git /tmp/godot-cpp-4.4
```

手动安装 Godot 4.4.x 后将可执行文件命名为 godot 或使用绝对路径。项目不自动下载依赖。

## 构建和运行

仓库根目录：

```bash
cmake -S . -B build/godot -DCMAKE_BUILD_TYPE=Release -DGAMEKIT_BUILD_GODOT=ON -DGAMEKIT_GODOT_CPP_DIR=/tmp/godot-cpp-4.4
cmake --build build/godot --target nautilus_godot_project -j4
godot --headless --path build/godot/godot/nautilus --editor --import
godot --path build/godot/godot/nautilus
```

修改源码应在 adapters/godot/nautilus/project 中完成，重新构建同步到构建目录。不要提交构建目录、库或生成资源。

W/S 前进后退，A/D 转向，Shift 冲刺，Ctrl 蹲下，空格跳跃，左键主动作，右键格挡，E 互动，R 种植，I/Tab 打开背包及玩法操作，F5 保存，F9 读取。存档在 user://，不是 Web localStorage。

## 验收

```bash
cmake --build build/godot -j4
ctest --test-dir build/godot --output-on-failure -R nautilus
godot --headless --path build/godot/godot/nautilus --editor --import
godot --headless --path build/godot/godot/nautilus --script res://smoke.gd
```

原生核心测试覆盖碰撞等规则，独立 smoke 验证扩展加载、真实移动、快照、存档与场景。人工验收：对准树、石头、建筑持续前进，角色停止、物体不消失；后退转向可离开；采集冷却期间仍有阻挡。

首版不追求 Web 美术等价：使用占位几何、第三人称跟随相机、简单背包和按钮、昼夜光照。GLB 资源绑定、动画、天气粒子、完整星图、UI 视觉还原、打包与其他平台另行实现。没有添加游戏私有资源库；后续通过根 assets/ 全局资源 ID 适配。尚未完成实际 Godot 运行验收时不得标记为已通过。
