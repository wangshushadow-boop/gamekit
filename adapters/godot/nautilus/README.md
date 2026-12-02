# Nautilus Godot 桌面版

Godot **4.7.2 stable**，Windows / Linux x86_64，GDExtension 使用 godot-cpp **10.0.0-stable** 的 4.7 API。游戏命令、20 ms 固定步、星球目录、地形、天气和存档来自 games/nautilus 的 C ABI。Godot 场景管理图像、输入、相机和 Control 界面。构建和运行均无需 Three.js。

## Windows 试玩

双击 `scripts/run_nautilus.cmd` 会先将 `games/nautilus/templates/character/player.yaml` 复制到导出目录，再启动 Windows 游戏。调整角色模板后，重新运行脚本即可生效。分发时复制整个 dist 目录，里面的 DLL、PCK、data/ 和资源署名都是产品的一部分。机器需要可用的 x64 MSVC 运行库。每次启动均显示四种生态的星球卡片。输入或随机生成 Seed，点击森林、海洋、沙漠或冰雪星球即可创建家园。有存档时可点击“继续上次游戏”回到离开时的星球。重新创建家园会先询问是否覆盖进度。存档位于 `user://nautilus.yaml`，写入先落到临时文件再替换，旅行保存失败会回退到出发前。

进入星球后即可用 W/S 或 ↑/↓ 前进、后退，用 A/D 或 ←/→ 左右转向。按 Esc 释放鼠标或关闭面板后，键盘可直接移动、跳跃、冲刺和防御。点击地表捕获鼠标，移动鼠标环视，左键主动作（攻击或采集），右键或 G 防御，Esc 解锁。Shift 冲刺，Ctrl 蹲下，空格跳跃，E 互动，R 种植。滚轮连续缩放，V 拟合宇宙，Home 返回地表。解锁后可点击可见星球。B 打开背包，H 打开家园，T 打开商店，M 打开星图。

## 依赖与构建

本地构建使用已有 C++20 工具链、CMake、Python 3、Node.js、原生 yaml-cpp 0.7+、Godot 4.7.2、匹配的 Windows 发布模板和 godot-cpp 源码。Windows 上 yaml-cpp 与游戏应使用相同 MSVC CRT（Release /MD）。以下是缺少依赖时手动执行的准备命令：

```sh
git clone --branch 10.0.0-stable --depth 1 https://github.com/godotengine/godot-cpp.git build/deps/godot-cpp-10
npm install --prefix build/deps/godot-art --no-save --no-package-lock @gltf-transform/core@4.2.1 @gltf-transform/extensions@4.2.1 meshoptimizer@0.23.0 draco3dgltf@1.5.7
python3 scripts/prepare_assets.py --print-commands
```

准备清单所列缺失的模型。转换工具只在构建目录解码 Draco、meshopt 和量化顶点，为 Godot 导入标准 GLB；使用根资源清单及游戏的角色挂点、尺寸配置，不修改原始模型。可通过 GAMEKIT_GODOT_ART_TOOLS 指向已有的本地转换工具目录。

在 **x64 开发者 PowerShell** 中配置（下面假设 Ninja、CMake、Python 和 Node.js 已在 PATH，yaml-cpp 安装于示例目录）：

```powershell
cmake -S . -B build/godot-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAMEKIT_BUILD_GODOT=ON "-DCMAKE_PREFIX_PATH=$PWD/build/deps/yaml-install" "-DGAMEKIT_GODOT_CPP_DIR=$PWD/build/deps/godot-cpp-10" "-DGAMEKIT_GODOT_EXECUTABLE=D:/Program/Godot/Standard/Godot_v4.7.2-stable_win64_console.exe"
cmake --build build/godot-win --target nautilus_windows
```

如果模板位于自定义位置，配置时额外传入 `-DGAMEKIT_GODOT_RELEASE_TEMPLATE=<windows_release_x86_64.exe 的绝对路径>`。默认由编辑器在其标准模板目录查找 4.7.2。要用编辑器查看游戏，打开 `build/godot-win/godot/nautilus/project.godot`。项目源文件位于 `adapters/godot/nautilus/project/`，修改后重新构建，编辑器目录属于生成产物。

Linux 使用同样的依赖和 `GAMEKIT_BUILD_GODOT=ON`、`GAMEKIT_GODOT_CPP_DIR`，构建 `nautilus_godot_project`。Windows 导出目标单独启用。

## 验收

```sh
godot --headless --path build/godot-win/godot/nautilus --editor --import
godot --headless --path build/godot-win/godot/nautilus --script res://smoke.gd
```

测试使用独立的临时存档，检查模型导入、角色骨骼和主手、移动、装备、交易、持久化、迁居及宇宙镜头。跨客户端可传递同版本 C++ 宇宙存档文本，两个进程平时各自存储和模拟。

## 公共快捷键设置

点击右下角「设置」或默认 F10，编辑两个绑定槽、删除、重置、冲突替换、保存及文本导入/导出。默认值来自 games/nautilus/config/input.yaml；个人配置独立于世界存档。两端可复制 YAML 文本互相导入。Esc、鼠标捕获及滚轮缩放仍是固定系统操作。浏览器与操作系统保留的键可能无法被捕获。

## 初始试玩物资与生物

新建家园默认装备普通工具，并发放钢制工具、10 浆果、10 种子、20 木材、20 石料、2 长椅和 2 小屋套件。背包中可点击两种工具进行双向换装。世界配置位于 games/nautilus/world.yaml；读档、旅行不会重复发放。默认刷新 3 只绒耳兔与 7 只壳角兽（含原有角色），同 Seed 出生点一致，新增生物避开水域和硬障碍。仅原始绒耳兔支持现有喂养跟随；其他为野生动物。未添加仅有美术的物种或武器。

## 增量构建与资源导入

更新仓库后需先构建 `nautilus_godot_project`，确保新增脚本和资源被复制到生成的 Godot 工程。首次构建或新增 GLB 等导入资源后，先执行 `godot --headless --path <构建目录>/godot/nautilus --editor --import` 再启动。装备独立 SVG 优先直接解码源文件，导出版本使用已导入纹理，不再要求新增图标预先生成导入缓存；缺失单个图标只显示通用占位并给出警告。无需删除 user:// 存档。

## 自由背包

背包上方保留七槽装备区，下方三个背包标签可切换或重命名（✎）。所有物品均可拖到任意空格、不同物品交换、相同物品堆叠；拖到另一个背包标签会尝试放入其首个空格，再切换背包整理。装备从任意包穿戴，换装回到来源格；卸下拖到具体空格，或拖到背包标签自动找空格。存档 v3 保存布局及名称；旧存档不会自动迁移或删除。新建家园体验完整物资。

背包人物预览支持按住鼠标左键水平拖动，连续 360° 旋转，松开停止；换装保留查看角度，不影响头像、世界相机或角色朝向。

## 鼠标光标

使用 assets/ui/cursors/nautilus 下共享的四张原创 SVG：普通箭头、指向、抓取和按住拖动。保持原生光标热点与鼠标锁定机制，锁定视角仍隐藏鼠标；浏览器原生物品拖放期间的反馈由平台控制。

## 混合动作模式

Q 前向闪避（可在按键设置修改）。普通走跑、后退、蹲伏和跳跃位移由 C++ 决定，新增 KayKit 1.1 精确动作名；攻击和闪避按权威阶段采样。闪避使用 Dodge_Forward 原始根位移的归一化曲线，20ms 固定步按 world.yaml 的期望距离推进，复用现有球面阻挡查询；不与普通移动叠加，碰撞损失不补偿，不提供无敌帧。角色骨骼水平位移仍在表现端消除。已登记六组 Rig_Medium 资源，构建前按 prepare_assets.py --print-commands 的提示手动补齐；不修改正式角色模型、存档格式或通用模块。新增键位后旧的个人键位配置按现有严格校验回到默认值。

Godot 构建同时转换原始角色 GLB 与合成动作 GLB，运行时实例化原始蒙皮和骨架，将合成文件中清单声明的独立动作安装到 `actions` 动画库并优先播放。外部动作仅绑定同名骨骼的位置与旋转，剔除缩放和非骨骼轨道，保持角色比例和装备挂点。基础角色、头像与背包预览共用该表现路径；动作加载失败会明确报错，smoke 验收不允许静默回退。Three.js 仍使用共享合成 GLB，C++ 权威位移不变。
