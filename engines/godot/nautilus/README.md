# Nautilus Godot 桌面版

局域网模式下，Godot 用角色快照的 `attackable` 决定锁定资格，用 `map.build_catalog` 中的名称和 `kind` 展示并发送制作、放置命令。设施面板读取当前会话的 `facilities[].actions`、每个任务的领取和取消标志，以及物品实例的实际数量。服务端在收到命令时按当时的状态复核。角色预测和权威移动共用地表碰撞后的位移进度判定。

启动后自动发现世界，无现有房主时在本机启动权威服务端。启动与操作见[局域网合作](../../../games/nautilus/README.md#开始游玩)。

先在主机运行 `scripts/windows/run_nautilus_server.cmd`，再在每台电脑运行 `scripts/windows/run_nautilus_client.cmd`。关闭客户端后，主机继续托管世界。

Godot **4.7.2 stable**，Windows / Linux x86_64，GDExtension 使用 godot-cpp **10.0.0-stable** 的 4.7 API。游戏命令、20 ms 固定步、星球目录、地形、天气和存档来自 games/nautilus 的 C ABI。Godot 场景管理图像、输入、相机和 Control 界面。构建和运行均无需 Three.js。

## 联机操作

按 M 打开星图，可搜索行星和分线，或点击 X–Z 投影上的星球。星系直属室内是黑洞主城，公共星的室内是空间站。旅行或交易待确认时，先等回执再提交下一项。掉线后点“重连原角色”回到原世界。房主重启导致加入码变化时，需要重新登录。

点击“业务中心”查看本角色当前可办的事项。可按页签浏览，或搜索标题和分类。点击一行先看详情与费用。需要确认的事项在报价或对象变化后要重新选择。关闭面板后恢复移动。常用路线如下。

- 在同一实例创建队伍，邀请同伴。对方接受后，队长可以带全队旅行。队友离线或目的地容量不足时全队留在原地。
- 在主城领取勘探委托，首次发现资源后按要求交样或领奖。赌场显示收费、上一次点数和收集进度，不发放金币奖金。
- 从主城港口登上公共客船。驾驶员每段支付 1 金币，可带一名乘员经太空、空间站抵达公共星，再经太空返回主城。乘员必须在线，独自旅行前先下船。
- 队长在主城接取副本，带队进入对应实例。按本队金色标记靠近机关与封印，在业务中心交互，通关后各自领奖。公开首领另有集结地点和轮次，选择同一分线参战，按实际贡献领取。
- 左上角显示服务器确认的动作阶段，短时提示区显示本人的命中、受击和失败原因。B 打开背包，点按穿戴，右键卸下，拖放可跨包移动物品。

### 私星与经营

1. 星球产权页在主城展示四个候选，也可以到其他无主星就地购买。购买前确认价格，购买第二颗星不会改变家园。访客需要登陆授权，建设、地形和防守分别授权。
2. 在地表选择地形或建造。地块图标出地基与入口，确认前检查材料和下游风险。地块施工与地表便携设施分别管理。
3. 经营一块灵田需要小屋、仓库、灵田和发电厂。在经营页安排入住，接通电网与物流，再排班、供电和排产。每人每班消耗一份浆果，发电每轮消耗一份木材。生产按世界时钟计时，结算之后由发起人领取。
4. 给访客登陆和建设权限后，可以另外授予生产代管。星主离线后，受托人只能推进已批准的班次。重连后在经营页查阅交接报告和待领成品。

### 市场和研究

同场向指定卖方求购，当前每单两件，单价 3 金币，签约时冻结 6 金币。卖方可分批当面交割，也可指定第三人使用现有线路承运。签收时卖方须在线。买方异地、离线或背包已满时，在邮件页领取。订单有效期为 120 秒世界时间，逾期双方同场办理退回。

主城科研工坊提供材料研究。发起人可以授权协作者投入本人采集的材料。投入资格与完成后的技术许可分别管理。

### 星球攻防与行星工程

- 在安全声明页发布或撤销保护。生效期间私星受保护，自己也不能进攻别人的私星。无主星的据点仍可争夺。
- 到公共星的同一分线下船，在据点争夺页核对参战名单。优先按小队、其次按公会、最后按个人分组。确认开战会将同场符合条件的双方成员纳入本轮。离线不判胜，离场后可返回原分线。控制权不改变产权或私人仓库权限。
- 两人到同一太空实例各自驾驶巡逻艇。进攻者可在星主航线上拦截，首次报警即开始计算增援时间。太空阶段可以撤离，不结算舰体伤害。星主先登陆，进攻方随后登陆。地面战中可锁定标为“敌方玩家”的对手，警员按报警时确定的方案增援。
- 行星工程需要自有星球和供能。每次推进会核销本期供电配额，下一项工程需要重新供电。可沿星图坐标轴迁移，或与同星系另一颗自有星球合并。确认前检查目标、消耗与保护状态。完成后按更新的星图返航。

## 星球家园

地表按 **H** 或点击“世界菜单”，选择便携设施，按“制作”消耗对应材料并获得套件。选择权限范围后按“放置”。若提示位置受阻，转身或移到空地再放，失败不消耗套件。这里的仓库、灵田和丹炉与业务中心的地块建筑分别管理。

靠近已放置的设施，在世界菜单按实例编号选中它。仓库支持从物品列表选择一叠并按数量双向转移。灵田消耗种子，成熟后收获灵草；丹炉消耗灵草，完成后领取回血丹。各自的产量和剩余时间显示在面板内。受伤后点「服用回血丹」。收回设施前先取空仓库或领取产物。

## Windows 试玩

地表静止时按左键，角色会朝选中的近战目标准备攻击。如果目标位于自动接敌范围内（`melee_assist_range_m`，默认 6 米），角色走到当前武器的攻击距离就停步，已经在范围内则原地出手。剑使用 `sword_range_m`（默认 2 米），斧使用 `axe_range_m`（默认 1.8 米）。服务端发布新值后，下次出手就使用新距离。实际伤害需要挥击时刀刃扫过目标碰撞体。方向输入可以打断自动接敌，按 Q 锁定可指定目标。自由挥动采集工具时，前方可采的木材、石料优先。猎弓按射击方向瞄准。

从地表滚轮拉远到整颗星球时，相机按星球半径过渡到星心视角。房屋、树石和动物在远景适当放大，地面行走时使用原有尺寸。半径达到 90 米的星球会在出生地附近生成盆地、林木、野生动物和适合建屋的陆地点。

地表日照随昼夜和天气变化。检查光照时，可在晴天正午分别查看森林和冰雪星球，确认草地保留绿色，人物四肢、盾牌与雪地之间有清晰的色差。

地表使用按米缩放的无缝纹理，近处可借纹理判断行走距离和坡度，拉远镜头时细纹逐渐淡化。角色、树木和建筑在近景投下日光阴影。

森林星球的树下混入落叶、泥土和细枝，林缘逐渐过渡到草地。四种蕨丛按星球种子摆放在树木周围，仅作为近景装饰。新环境需要按根资源库 README 准备 Forest Floor 和 Fern 02。

海洋星球使用带细砾的干湿沙滩、青绿色浅水和动态波纹。棕榈沿用已有树木与木材点的位置，可在森林与海洋之间旅行，观察两种地表和植被的切换。

沙漠星球使用按四米平铺的风成沙纹，高处过渡到赭色裸岩。层状砂岩标识石材点，枯树标识木材点；仙人掌点缀干地，绿洲棕榈沿生成水域的陆岸分布。装饰植物不参与采集。

冰雪星球以两米尺度的粉雪纹理表现雪脊，家园附近混入泥雪，陡峭山坡露出冷灰底岩。湖泊和河道使用带裂纹的冰面与霜白岸线；原木材点显示覆雪松树，石材点显示覆雪岩石。

冰雪远景使用冷色环境光照亮积雪，风积雪沿岸形成断续的雪舌。湖面以米制长裂纹标示冰层，细霜纹保留在近景。验收时以同一种子、同一高位俯视镜头分别检查夜间和正午的雪坡、冰岸与湖心。

首次按下文配置 `build/godot`，服务器主机还需要配置 WSL 的 `build/server`。修改源码后运行 `scripts/windows/build_nautilus.cmd` 重新导出。分发时复制整个 dist 目录，里面的 DLL、PCK、data/ 和资源署名都是产品的一部分。机器需要可用的 x64 MSVC 运行库。直接打开 `dist/Nautilus.exe` 可自动寻找或托管联机世界。只加入现有世界使用 `-- --client`。

WASD 按镜头方向移动，鼠标环视。自由移动时人物转向行进方向；Q 或鼠标中键锁定画面内附近可攻击的角色，再按解除。锁定时 W/S 接近或后撤，A/D 绕行，鼠标横移可切换目标。锁定与举盾独立：左键使用主手，按住右键使用副手盾。移动时按住 Shift 快跑，松开 Shift 恢复步行。双击 A/D/S 分别向左、右、后闪身。按 Alt 沿当前移动方向翻滚，原地按 Alt 向后闪避。左键短按轻击、长按重击，空格按住蓄力、松开才跳跃，按住越久起跳越高。Ctrl 蹲下，E 互动，R 种植。Esc 释放鼠标，滚轮缩放，V 查看宇宙，Home 返回地表。B 打开背包，H 和 T 打开包含家园设施与买卖操作的世界菜单，M 打开星图。

## 猎弓操作

装备猎弓后按住右键进入过肩瞄准，WASD 慢速走位。按住左键拉弦，准星收紧、弓弦提示音响起即为满弓。松开左键立即出箭，提前松开会射出较慢、伤害较低的箭。Q 锁定后镜头跟随目标，鼠标仍可微调提前量。松开右键或按 Alt 翻滚可取消拉弓。

网页调参工具可调整猎弓的蓄力时长、箭速和射程。服务端接受后，下一支箭使用新值。箭从持弓手沿直线飞行，到达怪物、地表、障碍物或最大射程时结束。树木和建筑采用简化碰撞体。

## 依赖与构建

[本机开发入口及平台 SDK](../../../scripts/local-dependencies.md#nautilus-本机开发)列出了服务端和网络依赖。两个客户端都需要 Godot WebRTC 1.2.2，手动将 [扩展包](https://github.com/godotengine/webrtc-native/releases/download/1.2.2-stable/godot-extension-webrtc_native.zip)解压到 `build/deps/webrtc`，使其包含 `addons/webrtc_native/webrtc_native.gdextension`。Windows 使用 `build/deps/jolt-5.3` 内的 Jolt 源码。

本地构建使用已有 C++20 工具链、CMake、Python 3、Node.js、原生 yaml-cpp 0.7+、Godot 4.7.2、匹配的 Windows 发布模板和 godot-cpp 源码。Windows 上 yaml-cpp 与游戏应使用相同 MSVC CRT（Release /MD）。以下是缺少依赖时手动执行的准备命令：

```sh
git clone --branch 10.0.0-stable --depth 1 https://github.com/godotengine/godot-cpp.git build/deps/godot-cpp-10
npm install --prefix build/deps/godot-art --no-save --no-package-lock @gltf-transform/core@4.2.1 @gltf-transform/extensions@4.2.1 meshoptimizer@0.23.0 draco3dgltf@1.5.7
python3 scripts/prepare_assets.py --print-commands
```

准备清单所列缺失的模型。转换工具只在构建目录解码 Draco、meshopt 和量化顶点，为 Godot 导入标准 GLB；使用根资源清单及游戏的角色挂点、尺寸配置，不修改原始模型。可通过 GAMEKIT_GODOT_ART_TOOLS 指向已有的本地转换工具目录。

在 **x64 开发者 PowerShell** 中配置（下面假设 Ninja、CMake、Python 和 Node.js 已在 PATH，yaml-cpp 安装于示例目录）：

```powershell
cmake -S . -B build/godot -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAMEKIT_BUILD_GODOT=ON -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DZLIB_USE_STATIC_LIBS=ON "-DCMAKE_PREFIX_PATH=$PWD/build/deps/yaml-install;$PWD/build/deps/windows/sdk" "-DGAMEKIT_GODOT_CPP_DIR=$PWD/build/deps/godot-cpp-10" "-DGAMEKIT_GODOT_EXECUTABLE=D:/Program/Godot/Standard/Godot_v4.7.2-stable_win64_console.exe"
cmake --build build/godot --target nautilus_local_windows
```

如果模板位于自定义位置，配置时额外传入 `-DGAMEKIT_GODOT_RELEASE_TEMPLATE=<windows_release_x86_64.exe 的绝对路径>`。默认由编辑器在其标准模板目录查找 4.7.2。要用编辑器查看游戏，打开 `build/godot/godot/nautilus/project.godot`。项目源文件位于 `engines/godot/nautilus/project/`，修改后重新构建，编辑器目录属于生成产物。

Linux 使用同样的依赖和 `GAMEKIT_BUILD_GODOT=ON`、`GAMEKIT_GODOT_CPP_DIR`，构建 `nautilus_godot_project`。Windows 导出目标单独启用。

## 验收

```sh
godot --headless --path build/godot/godot/nautilus --editor --import
godot --headless --path build/godot/godot/nautilus --script res://tests/live_rules_test.gd
godot --headless --path build/godot/godot/nautilus --script res://tests/frame_order_test.gd
godot --headless --path build/godot/godot/nautilus --script res://tests/world_operations_test.gd
godot --headless --path build/godot/godot/nautilus --script res://tests/star_map_test.gd
godot --headless --path build/godot/godot/nautilus --script res://tests/feedback_test.gd
godot --headless --path build/godot/godot/nautilus --script res://tests/cartesian_test.gd
godot --headless --path build/godot/godot/nautilus --script res://tests/weak_link_test.gd -- --motion-only
godot --headless --path build/godot/godot/nautilus --script res://tests/simulation_test.gd
godot --headless --path build/godot/godot/nautilus --script res://tests/client_projection_test.gd
godot --headless --path build/godot/godot/nautilus --script res://action_pose_test.gd
godot --headless --path build/godot/godot/nautilus --script res://smoke.gd
```

[模拟一致性](../../../games/nautilus/docs/architecture.md#godot-本机模拟)测试无需启动服务器。`simulation_test.gd` 将本地权威场景与客户端预测副本逐步对照，失败时打印步号、字段和两端数值。`--motion-only` 仅执行本机回放，不发起 WebRTC 连接。原生回归使用 `ctest --test-dir build/godot -L '^simulation$' --output-on-failure --no-tests=error`，须先构建相应测试目标。

当前 C ABI 与角色快照格式已更新，服务端、两个原生库和 Godot 脚本须一起重建。世界存档版本保持不变。

### 真实联机验收

在仓库根目录运行。Linux 构建需同时启用 Godot 和服务端，准备好本机的 godot-cpp、联机依赖及场景资源。下面假定构建目录为 `build/godot-linux`，Godot 4.7.2 在 PATH 上。Python 环境须可导入 aiortc 和 websockets。

```sh
build=build/godot-linux
project="$build/godot/nautilus"
game="$build/games/nautilus"
cmake --build "$build" --target nautilus_server nautilus_godot_project
godot --headless --path "$project" --editor --import
godot --headless --path "$project" --script res://tools/bake.gd -- "$PWD/$build/poses.txt"
set -- "$game/nautilus_server" "$game/data" "$PWD/$build/poses.txt"
python3 games/nautilus/tests/lan_test.py "$@" --projection
python3 games/nautilus/tests/lan_test.py "$@" --roundtrip
python3 games/nautilus/tests/godot_lan_test.py "$@" godot "$project"
python3 games/nautilus/tests/weak_link_test.py "$@" godot "$project"
```

[玩法用例](../../../games/nautilus/tests/godot_lan_test.py)默认按序执行全部 21 项。末尾追加 `--case engineering --case invasion` 可只跑行星工程与私星攻防。每项使用临时存档和独立角色目录，启动真实服务端与无界面客户端。脚本操作界面和输入，检查业务回执及后续权威帧。弱网用例通过本机代理为两条路径引入随机丢包和抖动，分别检查控制通道和独立运动通道。测试在收到可靠数据时额外积压一次 120 毫秒，验证预测重放。停止 1 秒时记录位置偏差，已发送的迟到输入和购买回执另给最多 3 秒完成，期间持续检查角色没有被旧输入推走。

## 主手快捷栏

地表 HUD 底部有四个初始为空的快捷槽。按 B 打开背包，将任意主手武器或工具从背包或穿戴位拖到任意一格。槽间拖动交换位置，右键清空绑定。关掉背包后按 1～4 切换，键位可在设置中修改。空槽保留当前装备。金色边框标出手持装备，浅绿色边框标出待切换装备。右侧按当前主副手显示可用攻击、采集和格挡。

切换动作默认 0.30 秒，角色可以继续走跑，中点同步更换手部模型、属性与操作提示。攻击、蓄力和闪避先完成，连续选择以最后一件为准。绑定随玩家存档和星球旅行，未设置绑定的存档从空栏开始。

## 公共快捷键设置

点击右下角「设置」或默认 F10，编辑两个绑定槽、删除、重置、冲突替换、保存及文本导入/导出。桌面默认值来自 engines/godot/nautilus/input_defaults.yaml，个人配置独立于世界存档。Esc、鼠标捕获及滚轮缩放仍是固定系统操作。浏览器与操作系统保留的键可能无法被捕获。

## 初始试玩物资与生物

新建家园默认装备剑，普通工具保留在背包，并发放建造锤、钢制工具、10 浆果、10 种子、20 木材、20 石料、2 长椅和 2 小屋套件。背包中可点击两种工具进行双向换装。开局物资位于 games/nautilus/config/items.yaml；读档、旅行不会重复发放。默认刷新 3 只绒耳兔与 52 只壳角兽（含原有角色），同 Seed 出生点一致，新增生物避开水域和硬障碍。仅原始绒耳兔支持现有喂养跟随；其他为野生动物。未添加仅有美术的物种或武器。

## 增量构建与资源导入

更新仓库后需先构建 `nautilus_godot_project`，确保新增脚本和资源被复制到生成的 Godot 工程。首次构建或新增 GLB 等导入资源后，先执行 `godot --headless --path <构建目录>/godot/nautilus --editor --import` 再启动。装备独立 SVG 优先直接解码源文件，导出版本使用已导入纹理，不再要求新增图标预先生成导入缓存；缺失单个图标只显示通用占位并给出警告。无需删除 user:// 存档。

## 自由背包

背包上方保留七槽装备区，下方三个背包标签可切换或重命名（✎）。所有物品均可拖到任意空格、不同物品交换、相同物品堆叠；拖到另一个背包标签会尝试放入其首个空格，再切换背包整理。装备从任意包穿戴，换装回到来源格；卸下拖到具体空格，或拖到背包标签自动找空格。存档 v3 保存布局及名称；旧存档不会自动迁移或删除。新建家园体验完整物资。

背包人物预览支持按住鼠标左键水平拖动，连续 360° 旋转，松开停止；换装保留查看角度，不影响头像、世界相机或角色朝向。

## 鼠标光标

使用 assets/ui/cursors/nautilus 下共享的四张原创 SVG：普通箭头、指向、抓取和按住拖动。保持原生光标热点与鼠标锁定机制，锁定视角仍隐藏鼠标；浏览器原生物品拖放期间的反馈由平台控制。

## 混合动作模式

主角使用 Quaternius UAL1 Standard 人形和基础动作，倒退时反播步行，猎弓使用 KayKit 举弓、拉弦和释放动作；砍树、剑击和格挡使用 UAL2 Standard。Alt 闪避按 motion.yaml 的持续时间和距离采样 Roll 曲线，C++ 下发翻滚期望距离，由适配层运动执行器处理球面移动和碰撞。

Godot 构建同时转换原始角色 GLB 与合成动作 GLB，运行时实例化原始蒙皮和骨架，将合成文件中清单声明的独立动作安装到 `actions` 动画库并优先播放。外部动作仅绑定同名骨骼的位置与旋转，剔除缩放和非骨骼轨道，保持角色比例和装备挂点。基础角色、头像与背包预览共用该表现路径；动作加载失败会明确报错，smoke 验收不允许静默回退。Three.js 仍使用共享合成 GLB，实际运动也通过统一运动提供者执行。

## 球面运动执行器第一阶段

Godot bridge 注册同步运动提供者。实际移动、碰撞后的位姿和径向跳跃积分由 Godot 适配层计算，C++ 保存反馈镜像用于战斗、AI 和存档；朝向意图、动作时序及翻滚距离仍由业务控制。底层使用 Godot Vector3/Geometry3D 与既有球面足迹；暂未接入 CharacterBody3D 或地形刚体物理。Smoke Test 新增运动提供者通行、阻挡和跳跃验证，原生 C API 测试验证业务不会二次推进位置。

## P1 战斗打击反馈（Godot）

- C++ 在命中结算后通过 `nautilus_read_impacts` 发布结构化事件；攻击阶段由 `nautilus_get_attack_state` 提供。有效窗口首步结算一次，尚不使用武器扫掠。
- `games/nautilus/config/battle.yaml` 调整剑击时序、动物硬直、硬直冷却、击退距离与时长；击退由现有运动提供者执行，死亡动物原地倒地直至重生。玩家死亡保持原有立即重生规则。
- `project/combat_feedback.yaml` 调节动画接触点、局部表现顿帧、后仰、倒地、镜头震动、粒子与音效。接触点为首版初始调校值，需要实际模型逐帧校准；视觉顿帧不暂停 C++ 世界。音效为程序合成占位，无新增第三方资源。
- Three.js 表现未改动；其共享 C++ 业务会得到同一战斗时序和受击规则。

## P2 精细化战斗

左键短按轻击、长按重击（剑/斧，消耗体力）；右键持盾防御，成功格挡后短时间内首次近战可反击。剑、斧、弓拥有独立业务时序、距离或倍率，均在 battle.yaml 配置。Godot 近战有效阶段通过同步 C ABI 采样独立隐藏骨架的手部挂点，按固定步及子采样检测刀刃线段与动物胶囊；每次攻击按实例 ID 去重，C++ 复核合法范围与视线。武器拖尾由可见挂点轨迹生成。盾牌先按装备、体力、方向粗筛，再检测冲撞路径与实际手部盾牌挂点的扩张盒；不是精确网格碰撞；猎弓使用飞行箭碰撞，重击暂用 Sword_Regular_B，动物胶囊和动画接触点需实机调校。Three.js 表现未改动，未注册扫掠时仍采用原有单次数值检测。

靠近到壳角兽 5 米内并进入其视线，它会主动追过来。看到它压低身形准备冲撞时，可以侧向闪身或举盾。拉开到离巢 10 米外，壳角兽会在追击时脱战归巢。野生生物之间保持中立，兔子受击会逃跑。

## P3 角色动作管理

攻击动作数据统一位于 `games/nautilus/config/battle.yaml`。剑三段、斧两段，工具与弓单段；左键短按轻击、长按重击、右键格挡、Alt 翻滚。默认整个攻击周期（包括自动接敌）可缓存一次输入，连击在上一段自然完成后触发；取消、格挡或暂停清空缓冲；闪避只允许在攻击前50%立即打断，后半段缓存一次等待结束；格挡、跳跃、移动保留各自取消窗口。不同动作消耗体力，冲刺持续消耗，延迟恢复；闪避初段无敌。盾牌新举起后的短窗口可触发一次完美格挡，伤害为零、敌人短暂眩晕并延长反击窗口。动物冲撞中韧性提高，冲击累计越过阈值才硬直。动画与武器查询共享动作语义，Godot 单独配置接触进度。Three.js 表现暂未接入 P3 动画语义。

### 连续闪避与测试体力

闪避优先于同一固定步的攻击命令；开始闪避清除旧连击和攻击缓冲，已经生效的伤害不回滚。一次闪避中可保存一次下一次闪避，方向按提交时记录，结束后首个固定步启动，不增加额外冷却，不重置当前动作，也不提前扣体力。暂停和死亡清空缓存。当前测试基础体力 300，恢复 60 点/秒，恢复延迟 0.2 秒。翻滚 0.4 秒、3.5 米、10 体力、0.22 秒无敌；闪身 0.32 秒、2 米、5 体力、0.1 秒无敌。两者共用一个高优先级缓冲槽；非最终平衡数值。

### 输入行为与可变跳跃

`input_behavior.yaml` 配置方向双击间隔（250ms）。左键按下提交攻击准备请求，松开提交释放；轻重击与蓄力由 C++ 权威时间计算。无重击定义的装备长按仍为普通攻击。地面跳跃在释放空格时提交，C++ 固定步累计地面蓄力时间，按比例确定 2.5–5 米/秒的起跳初速度；蓄力上限 0.25 秒，达到上限不会自动跳跃，空中使用正常重力。闪身使用 KayKit 四向专用动作，经构建期重定向至 Quaternius 骨架，不再使用步行占位或程序化侧倾。位移由现有 Motion Provider 按米处理，障碍、水域会缩短位移。默认键位变更后旧键位文件会被现有严格校验恢复默认。

**二段跳**：地面松开空格起跳，人在空中时再按一次空格立即向上跳。第二跳使用 `jump_speed` 作为起跳速度，原地和移动中均可使用，落地后恢复次数。

### 蓄力准备与闪避朝向

按住空格的权威蓄力进度由 C++ 快照提供。Godot 使用 SkeletonModifier3D 混合现有蹲姿采样，静止最大权重 0.9、移动最大权重 0.32，保持原走跑动画与实际速度；释放或进入其他动作时清除准备层。表现配置为 movement_visual.yaml。两种闪避都保存原业务朝向，实际位移后按球面切向平行传输；翻滚仅可见模型临时转向位移方向，末段恢复原朝向，后续主动移动仍按普通规则转向。未新增美术资源。

### 按下接敌与蓄力攻击

左键按下立即选择目标或原地准备；接敌期间仅行走并在近处减速，目标丢失、阻挡或超过 1.2 秒停止自动接敌。未锁定时选择前方 60° 内、6 米辅助范围内的目标；显式锁定优先。接敌期间计入按键时间，准备动画时钟冻结。达到攻击距离后至少准备 0.12 秒，松开时短按执行轻击、长按（0.25 秒）执行重击，满蓄力 0.8 秒保持至释放；重击倍率由既有 1.6 逐渐增加至 2.0（不含反击）。释放从已准备的前摇比例续播，不重新从零起播，命中前不产生伤害，实际启动扣体力。闪避、格挡、暂停取消未提交的攻击，后半段已提交攻击仍受 50% 取消规则。参数位于 battle.yaml。当前用已有武器动画采样，没有专用蓄力过渡动画或 Motion Warping；不同轻重攻击动画之间仍需实机调校。Three.js 仍使用直接攻击命令。

### 开发模式诊断

使用 [Windows 开发入口](../../../scripts/windows/run_nautilus_dev.cmd) 或 [Linux 开发入口](../../../scripts/linux/run_nautilus_dev.sh) 启动，登录世界后按以下键打开或关闭只读面板。普通游玩和仅加入世界时禁用这两个调试快捷键。

- **F7** 每 250 毫秒刷新帧率、视口渲染耗时、绘制调用和游戏通道收发速率。驱动不提供的计时显示为「—」。地表另显示角色与场景更新耗时、静态批次、动画采样、待确认输入和预测纠偏距离。
- **F9** 显示玩家与实体编号、实例、配置版本、坐标和输入确认序号。地表另显示生命、金币和动作阶段。联机帧没有提供的战斗判定计数不会显示。开发模式下可以通过 `combat_feedback.yaml` 的 `debug_enabled` 设置默认开关。

[网页调试工具](../../../tools/config-editor/README.md)的「运行监控」显示目录实例总数、在线人数、连接数、宿主调度轮数、收发字节和最近 50 条事件。步进耗时从调度起计至全部场景交回写权，包含轮询间隔，过载时可能跨轮。保存耗时取最近一次后台写入，收发量统计游戏通道载荷，包含分片头，不含信令。客户端开发日志只记录登录、旅行、退出和配置版本等事件，不记录角色凭证或加入码。

### 四向闪身动作

KayKit Free 1.1 Rig_Medium 的 Dodge_Left/Right/Backward/Forward 经离线重定向导入现有 UAL 骨架。按闪避请求方向相对身体朝向选取动作，保持原朝向。动画原始 0.375 秒，逻辑 0.32 秒；位移仍为 2 米，无敌 0.1 秒，体力 5。实际移动与阻挡仍由原 Motion Provider 执行；去除源根运动和水平骨盆位移，保留竖直起伏。构建缺少源 GLB 时打印固定版本的手动下载命令，不自动联网。Godot 专用动画已接入；Three.js 未更改方向动画选择。

## 联机配置

通过[独立网页调参工具](../../../games/nautilus/docs/configuration.md)校验、应用或写回项目。桌面端只接收服务端已经发布的版本。个人键位和主窗口尺寸仍在本机保存。

- 首次进入地表和迟加入时接收整套规则，后续只传更新的文件。客户端按 `rules_revision` 合并 `live_rules`，将原生规则暂存到会话临时目录。装备目录和移动预测使用同一套规则，版本切换后以新快照重新开始预测。
- Godot 使用 `input_defaults.yaml`、`input_behavior.yaml`、`movement_visual.yaml`、`combat_feedback.yaml` 和 `render_performance.yaml`。已经自定义的个人键位优先。网页端的按键与镜头配置由网页端处理。
- `config/presentation.yaml` 调整建筑预设、装备外观、模型尺寸、朝向和握柄。修改 `grip_offset_m` 可调整握点位置，`grip_quaternion` 的四个分量必须为有限数且不能全为零。更换模型、导入动作或修改骨架绑定需重新构建，并重新烘焙供服务端使用的姿态。
- `data/config/` 和 `data/client/` 供本机托管服务端读取。分发时保留这两个目录。连接其他世界时，以该世界发布的规则为准。

星球云层使用中性白色，云底保留浅阴影，夜间随天光变暗。

### 武器能力配置

逐招时序、动作集和装备能力位于 `config/definitions/abilities/`，武器、格挡和投射物的全局参数位于 `config/battle.yaml`。

### P4 状态仲裁

逐招动作配置 `actions.yaml` 使用 `required_tags`、`blocked_tags` 和 `granted_tags`，服务端发布时验证标签。全身动作与装备组独立计时但保持互斥，移动可并行。普通格挡硬直默认取消当前动作和待切换装备，已提交的装备不回退。

### P6 动画预算
NPC 表现动画按相机距离和视锥分级，完整/30Hz/10Hz/离屏暂停。锁定、战斗、受击及死亡表现保持完整。独立隐藏命中骨架不降频。参数位于 `config/runtime.yaml`，发布时同步刷新模拟与动画预算。

### P7 性能诊断与渲染开关

配置 `res://render_performance.yaml`（源码 `project/render_performance.yaml`）随联机版本刷新，可关闭 incremental_pose、batch_static，或将 pool_limit 设置为 0 做对照。静态景物合批仅处理支持的网格，动态采集点、武器命中骨架不受影响。导入网格没有内建 LOD 时不自动生成简化模型。

### R2.2 战斗几何
几何参数位于 `data/config/battle.yaml` 的 `combat.geometry`（源码位于 games/nautilus/config）。combat_feedback.yaml 仅维护表现反馈参数。Godot 隐藏骨架同步按 C++ 采样请求返回挂点变换，C++ 独立结算。可见人形使用相同世界根位置和业务相位。重新构建 native adapter 与游戏工程后运行 headless smoke。
