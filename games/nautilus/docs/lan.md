# Nautilus 多人局域网合作

带 Jolt 的服务端通过普通联机入口托管宇宙中的各类实例。按 [SDK 构建步骤](jolt-platform.md) 配置 `GAMEKIT_BUILD_PHYSICS=ON` 后，直接使用下方的 DATA、POSES 和端口参数启动。`--jolt-platform` 单独运行双人移动平台测试场景。

## 原生宿主与会话

| 入口 | 职责 |
| --- | --- |
| `server/main.cpp` | 解析启动参数，装配世界、姿态、规则和存档，选择宇宙宿主或 Jolt 平台场景。 |
| `server/native_connection.cpp` | Jolt 平台独立测试入口的套接字。 |
| `server/rtc_transport.cpp` | 校验登录、协商 WebRTC、传输权威快照。 |
| `server/player_session.cpp` | 校验加入码、绑定玩家身份，处理可靠与实时输入的序号和主人调参权限。 |
| `server/server_host.cpp` | 驱动 Universe 的 20 ms 固定步，按场景分组连接、推进活动实例和发送快照，调度存档检查点。 |
| `server/instance_connections.cpp` | 维护每条连接的兴趣集合，发送地图、增量和实时位姿。 |
| `server/world_store.cpp` | 持有数据库独占锁，恢复世界与访客；使用 SQLite WAL 事务提交角色、场景及事务回执。 |

稳定玩家编号用于重连，实例内会话号由目标运行时分配。Godot 和 Three.js 都从服务端获取星图。点击远处星球或选择目的地后，服务器先准备目的地和玩家资产，再切换该玩家的会话。其余玩家继续留驻。无人驻留的按需实例保存进度并释放运行资源，再次抵达时恢复。在线期间每三秒尝试一次活跃区检查点；资产请求在发布明确回执前提交数据库，失败则停止宿主，避免确认未落盘结果。

协议版本为 5，服务端和客户端需同步更新。FlatBuffers 命令通过 Scope 携带宇宙、实例和旅行代次。地图帧中的 scene_id 标识定义，instance_id 用于路由。旅行命令的载荷为 `V seq target_universe_id target_planet_id target_instance_id`。后两项必须恰有一项为正，另一项填零。选择星球时由宿主自动分线，指定实例时只允许目录中公开的分线、太空、室内和副本。私人星球保留星球入口。目标实例繁忙时等待最多 2 秒，超时后返回 NAUTILUS_QUEUE_FULL，保留源绑定，可用新序号重试。离开后再回到同一颗星球会产生新的旅行代次。服务器丢弃旧地址或旧代次的移动和动作输入，客户端收到新地图基线后重建角色、碰撞与插值缓存。当前宿主负责一个宇宙，暂不支持跨宇宙移交。

地表、太空、室内和副本的 self、players、actors 和 residents 使用同一套世界实体编号。账号、角色档案、控制会话与实体编号分开。地图 resources 行和动态 bushes 行的最后一项为实体编号，资源冷却仍按地图行序发送。C ABI 的 nautilus_resource 和 nautilus_bush 末尾新增 uint64_t id，调用方需重新编译。

地图基线中的 destinations 列出星球，routes 列出可指定的实例。scene_kind 依次用 0、1、2、3 标识地表、太空、室内和副本。非地表快照通过 residents 发布同实例在线角色的编号、位置和朝向。使用 WASD 移动，太空中还可按空格上升、Ctrl 下降。

### 旅行与资产确认

Godot 和网页端在登录首帧初始化世界和角色的待确认记录，地表、太空、室内和副本共用同一套会话字段。服务端在各实例的基线下发资产命令目录。两端在发出旅行请求时暂停新的资产提交和重复旅行，直到可靠帧的 `reliable_ack` 覆盖该命令。原地旅行和目标繁忙等失败也走确认流程。已提交的资产请求在收到明确结果前阻止旅行。

每笔请求先保存世界、原实例地址、持久流水、命令和参数。回执同时携带 `asset_reply_serial`、`asset_reply_command` 和 `asset_reply_result`。仅当流水及本连接的命令号同时匹配时才清除记录。重连保留原地址，重新分配连接命令号。原实例允许幂等重发，其他实例或过期代次仅按玩家、原地址、流水和请求内容核对日志。已提交且内容一致时返回原结果，否则返回过期错误 16，保留当前资产流水及输入水位。旧请求不会在新实例执行。

双人移动平台从 `platform_host.cpp` 启动，单独编译为 `nautilus_jolt_platform` 对象目标，通过原有的 `nautilus_server --jolt-platform` 入口运行。

在地表实例中，玩家的行走、起跳、落地和身体阻挡在服务端计算。地形三角面、住宅地板与台阶使用两端共用的几何定义。树木、资源、围栏及建筑从当前地表的物件列表创建简化碰撞体。建筑放置或拆除会刷新碰撞。每个固定步沿玩家脚底的径向施加重力，Godot 使用快照中的脚底世界坐标显示本机角色和队友。NPC 的自主移动沿用现有移动系统。

主机加载已有世界存档，首次运行时创建种子为 42 的森林星球。在线玩家共享世界，各自保留角色与物品。所有玩家离开后模拟暂停，服务端继续等待连接。

## 进入同一个世界

桌面默认启动时自动寻找世界，找到后加入，否则在具备服务端依赖的本机托管。只有一位玩家时也经过相同的连接、输入确认和存档流程。`--client` 仅加入已有世界，`--server` 持续托管。宿主退出将关闭该世界，长期游玩可使用独立宿主。自动托管的存档路径为 `user://nautilus-online.sqlite3`。旧版共用的 `nautilus.yaml` 保留原样，联机数据库采用 SQLite WAL（user_version 3，世界数据 schema 19）。旧 YAML 文件不会覆盖或自动迁移，新数据库独立创建。

构建网页并打开 `/nautilus/`。房主在「世界菜单 → 复制网页加入码」取得加入码，独立 Godot 宿主在启动日志中显示加入码。在网页中填写 `ws://房主的局域网地址:28777` 和加入码，即以访客身份加入。浏览器保存随机身份凭证和未确认资产请求，角色进度由服务端保存。断线后使用同一浏览器重新加入。HTTPS 网页须填写指向该宿主 WebSocket 端口的 WSS 反向代理地址。静态网页部署与权威服务端分开运行。

## 启动

Windows 主机先配置 `build/godot-win` 和 WSL 的 `build/jolt-server`，双击 `scripts/run_nautilus_server.cmd`。各台电脑使用同版导出，双击 `scripts/run_nautilus_client.cmd` 自动发现并连接。分发包可直接运行 `Nautilus.exe -- --client`。修改源码后先用 `scripts/build_nautilus.cmd` 重新导出。

在仓库根目录运行。下面假定 Linux 工程已启用 Godot 与 Physics，且本地已有 Jolt SDK、美术资源、godot-cpp 和 yaml-cpp。将 B 和 GODOT 改成自己的构建目录和编辑器路径。带 Physics 的 C++ 工程也可单独编译 nautilus_server。运行服务器需要可执行程序、其动态库、同版 data 目录和导出的轨迹文件。

```bash
B="$PWD/build/godot-linux"
GODOT="$PWD/build/tools/godot/Godot_v4.7.2-stable_linux.x86_64"
P="$B/godot/nautilus"
S="$B/games/nautilus/nautilus_server"
cmake --build "$B" --target nautilus_server nautilus_godot_project -j4
"$GODOT" --headless --path "$P" --editor --import
"$GODOT" --headless --path "$P" --script res://lan/bake.gd -- "$B/poses.txt"
"$S" "$P/data" "$B/poses.txt" 127.0.0.1 28777
```

直接启动 C++ 宿主时，标准输出提供主人码和访客码。Godot 宿主另在 UDP 28778 提供局域网发现，客户端拿到地址后直连 C++ 信令端口。Windows 使用 WSL 承载服务器时，客户端必须能访问 WSL 的信令端口和 ICE 候选地址，例如使用镜像网络。局域网使用 WS，HTTPS 网页通过 WSS 反向代理接入信令。主人码和角色凭证应保密。

## 联机操作

下表列出默认键位。Godot 联机客户端读取个人键位，攻击、格挡和瞄准由当前主副手装备决定。

| 操作 | 输入 |
|---|---|
| 旋转镜头、缩放、释放鼠标 | 点击场景后移动鼠标、滚轮、Esc |
| 按镜头方向前后左右移动 | WASD 或方向键，按住 Shift 快跑、Ctrl 蹲下 |
| 主手攻击 | 默认左键短按松开轻击，长按松开重击 |
| 副手动作 | 右键或 G，装备支持格挡时按住格挡、松开结束 |
| 跳跃 | 空格按住蓄力、松开起跳，在空中再按可二段跳 |
| 翻滚、垫步 | Alt 配合方向键翻滚，原地按 Alt 后滚，双击左、右或后退键垫步 |
| 锁定目标 | Q 或鼠标中键 |
| 互动、种植、采木、采石 | E 互动、R 种植，左上角按钮采木、采石 |
| 切换主手、买种子、卖浆果 | 左上角背包和按钮 |
| 制作套件、放置、拆最近的建筑 | 选择建筑后点击对应按钮 |

首次加入按配置发放物资。建筑、果丛和资源属于所在地表实例。玩家可独立旅行、就地制作和建拆，消耗和返还均结算到操作者背包。公共、私人及共享设施的查看、存取、使用、领取、拆除与管理由建筑级 ACL 判定；星球所有权不授予设施控制权。房主调参属于宿主管理权限。

## 数据与时序

服务器将连接绑定到独立角色，每次重连生成新会话。序号在该会话内单调递增。客户端只能发输入和业务请求，角色、目标合法性、资产与命中由现有 C++ 系统决定。输入成功仅代表入队。服务器每 20 ms 推进一次，每两步按接收方发送到期的角色状态、共享世界、命中反馈和本人的背包与金币。客户端立即预测自己的地面移动，按服务端确认序号重放未确认输入，小偏差平滑收敛。桌面预测复用 C++ 固定步运动控制器与独立 Jolt 碰撞世界；服务器仍裁决动作准入、碰撞、台阶、重力、动作根运动和命中。断流最多预测 12 个固定步（240 ms）。其他角色按服务器 tick 缓冲播放，目标缓冲随到包抖动在 100–240 ms 之间调节。慢连接可跳过快照和瞬时特效，后续快照恢复当前状态。

Godot 在构建后按装备、挂点与动画导出 65 个局部姿态。服务端在启动时校验必需轨迹，缺失或无效时退出。战斗时按最近采样还原姿态，原执行器连接相邻位置做扫掠。脊柱偏转使用近似计算，斜坡或大角度瞄准时可能与客户端骨架存在偏差。

### 距离订阅

服务端直接读取当前实例的 Cell 网格。网格边长由 `templates/performance.yaml` 的 `cell_m` 统一控制。订阅距离和发送预算由服务端启动时读取的 `templates/network_interest.yaml` 控制。

宇宙、室内和副本按三维直线距离决定进入与离开。每次投影中，`players` 和 `residents` 只包含订阅范围内的在线玩家，`online_count` 仍统计本实例全部在线玩家。地表玩家、NPC 和动物按球面弧长订阅，按下表分频。

| 接收者与角色的关系 | 默认角色状态频率 |
| --- | --- |
| 本人、当前交战对象或 30 米内 | 最高 25 Hz，本人另有 25 Hz 位置确认 |
| 30 至 80 米 | 10 Hz |
| 80 至 150 米 | 5 Hz |
| 已订阅，150 至 165 米 | 保持 5 Hz |
| 超过 165 米 | 可靠离场，交战对象例外 |

可靠帧用 `entered` 和完整角色行建立基线（角色行 11 项，末项为相对接收者可攻击标记），后续只发到期行，`left` 明确移除。命中双方额外保留两秒。可靠与实时通道共用接收者的订阅名单；`players` 表示已订阅的在线玩家，`online_count` 是本实例全部在线人数。密集区域默认每个客户端每次可靠帧最多 64 个角色，每模拟步最多 32 个远端玩家位置包，超额时延后更新。建筑、资源和飞行中的箭矢继续通过共享世界快照发送。

运行 `ctest --preset dev -R nautilus.interest -V` 可验证弧长边界、滞回、交战优先和 32/128/512 角色分散与聚集时的更新预算。`lan_test.py` 另用短半径测试场景验证真实 WebRTC 双通道 上的离场、重新入场及基线恢复。

## 验收

```bash
# 针对 Godot 和服务端的数据一致性回归
python3 games/nautilus/tests/lan_test.py "$S" "$P/data" "$B/poses.txt" --projection
"$GODOT" --headless --path "$P" --script res://lan/client_projection_test.gd
ctest --test-dir "$B" -R 'nautilus\.(warehouse_actions|motion_collision|planet_motion)$' --output-on-failure

python3 games/nautilus/tests/lan_test.py "$S" "$P/data" "$B/poses.txt" "$GODOT" "$P"
```

测试启动临时进程，检查无效码、重复登录、共享采集、建筑权限、物品隔离、重复交易、断线恢复和非法命令。另用临时敌对场景验证主人离线后访客的真实命中。最后启动两个无窗口 Godot 进程，从键鼠事件验证访客按镜头横移、攻击、格挡与翻滚，并检查双方都看到起跳和落地。省略最后两个参数只运行服务器测试。


### 原生动作预测（共享架构 P2）

Godot 本机角色与权威角色直接运行同一个 `ActionSystem`、`StateController`、`ActorInputController`、`AbilityActions` 和 `EquipmentActions`。客户端从 `actor_simulation` 恢复实际动作组、实例序号、未执行命令、缓冲、装备事实、状态效果、体力预算、接敌目标与剩余距离、攻击朝向和瞄准射线（当前格式 v8）；`rules_revision` 绑定对应服务端 YAML 版本。原生预测使用同一配置加载器和独立规则包。客户端无真实资产或伤害写入端口；预测体力仅为本地估计。装备到提交边界等待权威结果；已知显式敌对目标使用相同的近战准入、接敌与攻击转向规则，未知事实不伪造权限。已知资源、目标和遮挡使用共享 WorldQuery 与几何规则；未知事实等待权威确认，真正盾牌/伤害/采集结果只由服务器提交。

脚本只保存带 tick 的原始输入、可见世界历史与 ACK，固定步调用 C ABI，再将 C++ 输出帧转换为动画。已移除候选准入网络表、独立客户端攻击采样、旧动作预播分支和旧 Godot 运动 Provider。远端只插值服务端采样，不运行第二套动作状态机。

### 弱网移动验证

使用同一个构建的服务端、数据、轨迹、Godot 和项目路径运行：

```bash
python3 games/nautilus/tests/weak_link_test.py "$S" "$P/data" "$B/poses.txt" "$GODOT" "$P"
```

真实 WebRTC 会话经测试用的 UDP 代理连接权威服。每方向延迟 40–60 ms、独立丢包 1%，允许乱序。三组随机种子 11、37、83 分别验证可靠输入和实时输入。断言覆盖本地按键响应、远端停顿、撞墙偏差、停止收敛和单帧回拉，要求两条受损路径都实际传输并丢弃数据包。

### 统一协议与构建依赖

`games/nautilus/network/game.fbs` 为三端生成绑定。WebSocket 负责登录、SDP 和 ICE，游戏消息由 WebRTC DataChannel 承载。通道 0 可靠有序，发送事务、离散动作、规则和快照。通道 1 无序且零重传，发送连续输入、瞄准和按距离订阅的位置。每条可靠快照收到应用层确认后再构造下一份，期间继续累计事件。快照字段直接写入 FlexBuffers，以 zlib 压缩并封装为 FlatBuffers WorldFrame，较大的可靠消息分片传输。

C++ 需要 FlatBuffers 25.2.10 的 CMake 包与宿主机 flatc、zlib，以及服务端专用的 libdatachannel 0.24.0。Godot 桌面需要 webrtc-native 1.2.2-stable。网页使用浏览器原生 WebRTC，可在 `config/webrtc.json` 配置部署环境的 ICE 服务。将本机安装前缀加入 `CMAKE_PREFIX_PATH`，将 flatc 放入 PATH。网页构建前运行：

```bash
npm install --prefix build/web/wire --no-save --no-package-lock flatbuffers@25.2.10 esbuild@0.25.12 fflate@0.8.2
```

验收环境另外需要 websockets 16、aiortc 1.14、Python flatbuffers 25.2.10、Playwright 和 Chromium。构建网页之后可运行正式客户端入口的交叉测试：

```bash
python3 games/nautilus/tests/cross_client_test.py "$S" "$P/data" "$B/poses.txt" "$GODOT" "$P" build/web/site build/web/deps
```

在仓库根目录可用以下命令准备宿主依赖。

```bash
curl -fL https://github.com/godotengine/webrtc-native/releases/download/1.2.2-stable/godot-extension-webrtc_native.zip -o /tmp/nautilus-webrtc.zip
echo "98e9446921740d995bd9ca1be48798dc3c2ceed51e044a25ce18b3cff11f56e5  /tmp/nautilus-webrtc.zip" | sha256sum -c - && unzip -oq /tmp/nautilus-webrtc.zip -d build/deps/webrtc
```

### 统一运动、世界查询与预测恢复（P1–P7）

桌面客户端与权威角色通过 `ActorSimulation::step` 共用完整 50Hz 固定步。`nautilus::step_motion` 生成并仲裁统一运动贡献，负责速度、坡度、姿态、接敌、闪避、外力、攻击朝向和反馈预算。所有角色每个固定步最多提交一次 `MotionStep`；轻量 NPC 通过同一仲裁器提交意图，不再有单独的物理或能力推进入口。服务端保留全体角色阶段屏障和权威效果；`ActorPrediction` 仅持有本机估计状态与公开目标事实，复用固定步但不接入权威效果端口。地表协议、空间查询、Jolt 碰撞和快照编码归 `surface` 适配层，后续场景独立提供对应端口。

`ActorWorldQuery` 提供目标和资源事实、遮挡和射线查询。两端使用同一选敌、采集范围、瞄准点、几何求交和单次发射消费规则；实际盾牌命中、伤害与库存事务仍由服务器负责。共享固定步产生有效段、首次效果、末次效果和投射物发射请求；权威执行器不再修改预测动作的消费标记。命中去重、刃线缓存和实际命中结果不进入预测快照。显式目标事实未知返回 NOT_READY，已知拒绝返回 DENIED，输入历史保留原始命令直至权威确认。两端使用同一 `PlanetCollisionScene` 构建独立 Jolt 世界，预测身体尺寸由共享配置和几何定义读取，脚本不再传入尺寸或运动倍率。C ABI `nautilus_motion_scene_world` 一次提交建筑、可见角色和资源冷却标志；旧分散场景接口退出。

角色模拟快照 v8 记录效果实例编号、效果编号、施加时长、剩余时间和下一实例编号。标签与叠加策略由同版游戏规则恢复，击退与韧性单独保存。采集目标使用全局实体编号。服务端和 Godot 原生扩展需一起更新，旧快照在解码时拒绝。地图基线中的资源编号经 `nautilus_motion_obstacle.id` 传入本机预测网格，资源冷却数组按同一份地图的行序传输。地物编号为 0，资源和建筑使用非零世界实体编号。

完整可靠快照携带 `actor_simulation`（v8）、`rules_revision`、`ack`、`reliable_ack`、`aim_ack` 和同 tick 表现帧。三种确认分别消费持续运动、可靠动作及瞄准。快速位置包使用 schema 中的 `Motion`，携带场景地址、tick、角色、位姿与输入确认，不再传输运动控制字段。服务端按实际收到的序号顺序和固定步执行输入，不信任客户端 tick 或位置。

`motion_timeline.gd` 将未确认的移动、动作、换装、瞄准输入绑定整数预测 tick；`world_history.gd` 保存有界可靠世界样本与远端位置样本。每步按前一权威 tick 可知事实恢复场景，禁止未来位姿数据覆盖较旧的可靠快照。接收新基线时删除已确认输入，将仍未确认且已落后基线的输入移到基线下一步，恢复并重放至本地预测进度。最多预测 12 步；规则版本、地图或角色实例变化按新基线重置。已知历史不是完整服务端历史，无法预测未知敌对、隐藏碰撞或尚未发生的权威效果。远端播放由独立 `remote_track.gd` 负责。

原生对照测试从真实 Game 快照初始化一次预测实例，再将同样的原始输入交给两端，比较位置、朝向、跳跃、闪避、攻击阶段和实例序号，不再由测试手工指定动作准入或姿态。执行：

```bash
ctest --test-dir "$B" -R 'nautilus\.(planet_motion|motion_prediction|planet_physics|jolt_platform)$' -V
"$GODOT" --headless --path "$P" --editor --import
"$GODOT" --headless --path "$P" --script res://lan/weak_link_test.gd -- --motion-only
```

完整验收仍要求 Godot 导入、LAN、弱网、战斗与性能回归实际通过，不以原生测试代替真实客户端验收。

### B 阶段共享边界

角色输入组件、武器能力状态和先天能力实例独立，控制者只提交意图。AI 行为时钟不参与技能推进；冲撞阶段由先天能力的独立动作标识和目标管理。`ActorSimulation` 通过 `ActorMotionInput`、`AttackMotionFacts` 和 `MotionStep` 装配动作与运动，运动域不读取 ActionSystem 私有成员。共享运动状态仅保存场景局部位移、速度和可选支撑参考系，地表高度与径向速度由 surface 适配层解释。自由空间可提供无支撑参考系；地表起跳要求场景提供发射轴。实际地表物理与网络格式由 surface 负责，目前不包含自由空间物理实现。

资产命令统一为 `universe_id instance_id epoch Q network_seq asset_seq op args`，`asset_seq` 是持久玩家的连续序号，不随重连重置；客户端每次只保留一个待确认资产操作，收到 `asset_seq`、`asset_result` 后刷新。最近相同请求返回持久结果，过旧或冲突序号拒绝。普通输入和动画驱动的换装保持动作通道；实际资产变化与显式命令进入同一全局事务日志，提交成功后发布。建造参数包含初始访问范围，生产取消与领取都必须携带任务实例编号。服务端采用单进程串行领域操作、独立 SQLite 单写者与提交发布屏障，非跨进程数据库事务。

### 独立登录凭证

联机 JOIN2 使用 256 位随机凭证，不再用角色名作为登录密钥。桌面端在本地角色档案保存凭证，网页在浏览器本地存储保存；服务端仅保存 SHA-256 摘要。角色名只是本地选择档案的标签，同名不会取得他人身份。请备份身份档案；丢失凭证不能凭名称找回资产。Linux 服务端需要 OpenSSL 开发库（`sudo apt install libssl-dev`）。当前仍是可信局域网传输，原生链路未加密，不适合直接公网开放。

### 资产持久化与重连

联机宿主依赖 SQLite3 与 OpenSSL 开发库（Linux：`sudo apt install libsqlite3-dev libssl-dev`）。资产请求使用稳定玩家 ID、世界 UUID 与持久序号；服务器永久保留请求及结果，历史请求匹配原载荷才重放回执，不重复执行。Godot 和网页先保存待确认请求，收到对应明确回执后清理，重连时仅向原世界、原场景重发。场景不匹配或本地档案损坏时拒绝重放，需核对本地档案。动画驱动的换装保留动作时间线，其实际变更与采集等权威效果进入统一事务日志。SQLite schema 2 按物品、建筑、权限、设施及生产历史分记录更新；独立写入线程使用有界 FIFO 批次，主线程不直接执行数据库 I/O。新权威状态只在提交后发布，写入失败停止宿主。背包、装备及快捷栏操作只捕获相关角色，设施与采集仍捕获涉及场景；定期检查点只采集活跃实例；目录变化（加入、旅行、退出等）仍执行结构检查点。当前是单进程、单写者持久化，不代表已验证大型 MMO 并发容量。


## 场景工作线程

联机服务通过环境变量 `NAUTILUS_SCENE_WORKERS` 设置线程池大小。未设置或设为 0 时按硬件并发数选择，超过两个逻辑处理器时预留一个，自动模式使用 2 到 8 个线程。也可以显式指定 1 到 64。单工作线程适合串行排查。非法值会阻止启动。

首次调度活动场景时创建线程池。各场景分别完成、回收和发布。单场景超时只跳过自己的新任务，时间以实际完成的固定步推进。当线程全部繁忙、持久化队列饱和或管理员更新全局配置时，仍可能出现整体延迟。调度和存档规则见[宇宙设计](universe-design.md)，压力测试见[场景压测](scene-stress.md)。
