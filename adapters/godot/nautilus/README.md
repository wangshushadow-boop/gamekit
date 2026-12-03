# Nautilus Godot 桌面版

通过 `scripts/run_nautilus.cmd` 启动时，每次都会清除个人键位并使用默认设置（左键为主手动作）。游戏进度会保留。

Godot **4.7.2 stable**，Windows / Linux x86_64，GDExtension 使用 godot-cpp **10.0.0-stable** 的 4.7 API。游戏命令、20 ms 固定步、星球目录、地形、天气和存档来自 games/nautilus 的 C ABI。Godot 场景管理图像、输入、相机和 Control 界面。构建和运行均无需 Three.js。

## Windows 试玩

地表近战时，周围有生物时按左键（包括正后方），角色会在挥击前摇中转向目标。地面静止出手时，如果目标在 1.8 米以外、6 米以内（可通过 `world.yaml` 的 `melee_assist_range_m` 调整），角色会先走近，再停步挥击；已经够得着时原地攻击。方向输入可以打断自动接敌；挥击和收招期间角色站定，随后恢复移动。近战命中距离为 1.8 米，镜头仍可自由环视。优先选择已经够得着的生物，其中优先打面前的，朝向相近时优先打更近的。按 Q 锁定可以明确指定对手。自由挥动采集工具时，前方可采的木材、石料优先；使用猎弓时仍按射击方向瞄准。

从地表滚轮拉远到整颗星球时，相机按星球半径过渡到星心视角。房屋、树石和动物在远景适当放大，地面行走时使用原有尺寸。半径达到 90 米的星球会在出生地附近生成盆地、林木、野生动物和适合建屋的陆地点。

地表日照随昼夜和天气变化。检查光照时，可在晴天正午分别查看森林和冰雪星球，确认草地保留绿色，人物四肢、盾牌与雪地之间有清晰的色差。

首次按下文配置 `build/godot-win` 后，双击 `scripts/run_nautilus.cmd` 会复用已配置的工具，增量编译并重新导出 Windows 游戏（含角色模板）。构建成功后启动新版本，构建失败则退出。分发时复制整个 dist 目录，里面的 DLL、PCK、data/ 和资源署名都是产品的一部分。机器需要可用的 x64 MSVC 运行库。每次启动均显示四种生态的星球卡片。输入或随机生成 Seed，点击森林、海洋、沙漠或冰雪星球即可创建家园。有存档时可点击“继续上次游戏”回到离开时的星球。重新创建家园会先询问是否覆盖进度。存档位于 `user://nautilus.yaml`，写入先落到临时文件再替换，旅行保存失败会回退到出发前。

WASD 按镜头方向移动，鼠标环视。自由移动时人物转向行进方向；Q 或鼠标中键锁定画面内的附近野兽，再按解除。锁定时 W/S 接近或后撤，A/D 绕行，鼠标横移可切换目标。锁定与举盾独立：左键使用主手，按住右键使用副手盾。双击 W 并保持第二次按下进入冲刺，双击 A/D/S 分别向左/右/后闪身；Shift+方向键向输入方向翻滚，单独 Shift 向身体后方翻滚。左键短按轻击、长按重击，空格按住蓄力、松开才跳跃，按住越久起跳越高。Ctrl 蹲下，E 互动，R 种植。Esc 释放鼠标，滚轮缩放，V 查看宇宙，Home 返回地表。B 打开背包，H 打开家园，T 打开商店，M 打开星图。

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

点击右下角「设置」或默认 F10，编辑两个绑定槽、删除、重置、冲突替换、保存及文本导入/导出。桌面默认值来自 adapters/godot/nautilus/input_defaults.yaml，个人配置独立于世界存档。Esc、鼠标捕获及滚轮缩放仍是固定系统操作。浏览器与操作系统保留的键可能无法被捕获。

## 初始试玩物资与生物

新建家园默认装备剑，普通工具保留在背包，并发放钢制工具、10 浆果、10 种子、20 木材、20 石料、2 长椅和 2 小屋套件。背包中可点击两种工具进行双向换装。世界配置位于 games/nautilus/world.yaml；读档、旅行不会重复发放。默认刷新 3 只绒耳兔与 12 只壳角兽（含原有角色），同 Seed 出生点一致，新增生物避开水域和硬障碍。仅原始绒耳兔支持现有喂养跟随；其他为野生动物。未添加仅有美术的物种或武器。

## 增量构建与资源导入

更新仓库后需先构建 `nautilus_godot_project`，确保新增脚本和资源被复制到生成的 Godot 工程。首次构建或新增 GLB 等导入资源后，先执行 `godot --headless --path <构建目录>/godot/nautilus --editor --import` 再启动。装备独立 SVG 优先直接解码源文件，导出版本使用已导入纹理，不再要求新增图标预先生成导入缓存；缺失单个图标只显示通用占位并给出警告。无需删除 user:// 存档。

## 自由背包

背包上方保留七槽装备区，下方三个背包标签可切换或重命名（✎）。所有物品均可拖到任意空格、不同物品交换、相同物品堆叠；拖到另一个背包标签会尝试放入其首个空格，再切换背包整理。装备从任意包穿戴，换装回到来源格；卸下拖到具体空格，或拖到背包标签自动找空格。存档 v3 保存布局及名称；旧存档不会自动迁移或删除。新建家园体验完整物资。

背包人物预览支持按住鼠标左键水平拖动，连续 360° 旋转，松开停止；换装保留查看角度，不影响头像、世界相机或角色朝向。

## 鼠标光标

使用 assets/ui/cursors/nautilus 下共享的四张原创 SVG：普通箭头、指向、抓取和按住拖动。保持原生光标热点与鼠标锁定机制，锁定视角仍隐藏鼠标；浏览器原生物品拖放期间的反馈由平台控制。

## 混合动作模式

主角使用 Quaternius UAL1 Standard 人形和基础动作，倒退时反播步行，弓使用单手发射占位；砍树、剑击和格挡使用 UAL2 Standard。Shift 闪避按 world.yaml 的持续时间和距离采样 Roll 曲线，C++ 下发翻滚期望距离，由适配层运动执行器处理球面移动和碰撞。

Godot 构建同时转换原始角色 GLB 与合成动作 GLB，运行时实例化原始蒙皮和骨架，将合成文件中清单声明的独立动作安装到 `actions` 动画库并优先播放。外部动作仅绑定同名骨骼的位置与旋转，剔除缩放和非骨骼轨道，保持角色比例和装备挂点。基础角色、头像与背包预览共用该表现路径；动作加载失败会明确报错，smoke 验收不允许静默回退。Three.js 仍使用共享合成 GLB，实际运动也通过统一运动提供者执行。

## 球面运动执行器第一阶段

Godot bridge 注册同步运动提供者。实际移动、碰撞后的位姿和径向跳跃积分由 Godot 适配层计算，C++ 保存反馈镜像用于战斗、AI 和存档；朝向意图、动作时序及翻滚距离仍由业务控制。底层使用 Godot Vector3/Geometry3D 与既有球面足迹；暂未接入 CharacterBody3D 或地形刚体物理。Smoke Test 新增运动提供者通行、阻挡和跳跃验证，原生 C API 测试验证业务不会二次推进位置。

## P1 战斗打击反馈（Godot）

- C++ 在命中结算后通过 `nautilus_read_impacts` 发布结构化事件；攻击阶段由 `nautilus_get_attack_state` 提供。有效窗口首步结算一次，尚不使用武器扫掠。
- `games/nautilus/world.yaml` 调整剑击时序、动物硬直、硬直冷却、击退距离与时长；击退由现有运动提供者执行，死亡动物原地倒地直至重生。玩家死亡保持原有立即重生规则。
- `project/combat_feedback.yaml` 调节动画接触点、局部表现顿帧、后仰、倒地、镜头震动、粒子与音效。接触点为首版初始调校值，需要实际模型逐帧校准；视觉顿帧不暂停 C++ 世界。音效为程序合成占位，无新增第三方资源。
- Three.js 表现未改动；其共享 C++ 业务会得到同一战斗时序和受击规则。

## P2 精细化战斗

左键短按轻击、长按重击（剑/斧，消耗体力）；右键持盾防御，成功格挡后短时间内首次近战可反击。剑、斧、弓拥有独立业务时序、距离或倍率，均在 world.yaml 配置。Godot 近战有效阶段通过同步 C ABI 采样独立隐藏骨架的手部挂点，按固定步及子采样检测刀刃线段与动物胶囊；每次攻击按实例 ID 去重，C++ 复核合法范围与视线。武器拖尾由可见挂点轨迹生成。盾牌先按装备、体力、方向粗筛，再检测冲撞路径与实际手部盾牌挂点的扩张盒；不是精确网格碰撞；弓仍是直接命中，重击暂用 Sword_Regular_B，动物胶囊和动画接触点需实机调校。Three.js 表现未改动，未注册扫掠时仍采用原有单次数值检测。

野生生物互为中立，不再互相攻击。玩家不主动攻击时，壳角兽不会主动发起战斗；受到玩家攻击后仍会反击，兔子仍会逃跑。

## P3 角色动作管理

攻击动作数据统一位于 `games/nautilus/templates/combat/actions.yaml`。剑三段、斧两段，工具与弓单段；左键短按轻击、长按重击、右键格挡、Shift 翻滚。默认整个攻击周期（包括自动接敌）可缓存一次输入，连击在上一段自然完成后触发；取消、格挡或暂停清空缓冲；闪避只允许在攻击前50%立即打断，后半段缓存一次等待结束；格挡、跳跃、移动保留各自取消窗口。不同动作消耗体力，冲刺持续消耗，延迟恢复；闪避初段无敌。盾牌新举起后的短窗口可触发一次完美格挡，伤害为零、敌人短暂眩晕并延长反击窗口。动物冲撞中韧性提高，冲击累计越过阈值才硬直。动画与武器查询共享动作语义，Godot 单独配置接触进度。Three.js 表现暂未接入 P3 动画语义。

### 连续闪避与测试体力

闪避优先于同一固定步的攻击命令；开始闪避清除旧连击和攻击缓冲，已经生效的伤害不回滚。一次闪避中可保存一次下一次闪避，方向按提交时记录，结束后首个固定步启动，不增加额外冷却，不重置当前动作，也不提前扣体力。暂停和死亡清空缓存。当前测试基础体力 300，恢复 60 点/秒，恢复延迟 0.2 秒。翻滚 0.4 秒、3.5 米、10 体力、0.22 秒无敌；闪身 0.2 秒、2 米、5 体力、0.1 秒无敌。两者共用一个高优先级缓冲槽；非最终平衡数值。

### 输入行为与可变跳跃

`input_behavior.yaml` 配置双击间隔和长按阈值（默认均为 250ms），由 Godot 输入识别器处理。攻击按住仅记录时长，不额外预摆攻击姿势；松开提交轻击或重击意图，自动接敌只显示行走/待机，接敌后开始正式攻击；无重击定义的装备长按不执行重击。跳跃仅在释放空格时提交，C++ 固定步累计地面蓄力时间，按比例确定 2.5–5 米/秒的起跳初速度；蓄力上限 0.25 秒，达到上限不会自动跳跃，空中使用正常重力。闪身暂使用已有步行动画加侧倾，不引入新资源。位移由现有 Motion Provider 按米处理，障碍、水域会缩短位移。默认键位变更后旧键位文件会被现有严格校验恢复默认。
