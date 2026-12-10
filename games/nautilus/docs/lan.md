# Nautilus 多人局域网合作

带 Jolt 的服务端通过普通联机入口托管星球。按 [SDK 构建步骤](jolt-platform.md) 配置 `GAMEKIT_BUILD_PHYSICS=ON` 后，直接使用下方的 DATA、POSES 和端口参数启动。`--jolt-platform` 单独运行双人移动平台测试场景。

玩家的行走、起跳、落地和身体阻挡在服务端计算。地形三角面、住宅地板与台阶使用两端共用的几何定义。树木、资源、围栏及建筑从当前星球的实例列表创建简化碰撞体。建筑放置或拆除会刷新碰撞。每个固定步沿玩家脚底的径向施加重力，Godot 使用快照中的脚底世界坐标显示本机角色和队友。NPC 的自主移动沿用现有移动系统。

主机加载已有世界存档，首次运行时创建种子为 42 的森林星球。在线玩家共享世界，各自保留角色与物品。所有玩家离开后模拟暂停，服务端继续等待连接。

## 进入同一个世界

桌面默认启动时自动寻找世界，找到后加入，否则在具备服务端依赖的本机托管。只有一位玩家时也经过相同的连接、输入确认和存档流程。`--client` 仅加入已有世界，`--server` 持续托管。宿主退出将关闭该世界，长期游玩可使用独立宿主。自动托管的存档路径为 `user://nautilus-online.yaml`。旧版共用的 `nautilus.yaml` 保留原样，之前的联机世界如需继续使用，请在停服后由房主确认来源并复制到新路径。

构建网页并打开 `/nautilus/`。房主在「世界菜单 → 复制网页加入码」取得加入码，独立 Godot 宿主在启动日志中显示加入码。在网页中填写 `ws://房主的局域网地址:28780` 和加入码，即以访客身份加入。浏览器只保存角色编号，角色进度由同一个服务端保存。断线后使用同一浏览器重新加入。HTTPS 网页须填写指向该宿主 WebSocket 端口的 WSS 反向代理地址。静态网页部署与权威服务端分开运行。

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

上例直接启动原生服务端，用于 TCP 协议测试。Windows 启动脚本另提供 UDP 28778 自动发现和 TCP 转发。主机上第一个本地客户端可使用主人角色，其他连接以访客身份加入。访客按本机用户和本地窗口编号恢复角色，同一编号同时只允许一个会话。

**只用于可信局域网。** TCP 传输未加密，加入码是持有者凭证。请勿转发到公网。客户端必须使用与服务端相同的资源和配置，模型、动作或装备配置变化后重新导出。当前没有完整的资源版本协商。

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
| 制作套件、放置、拆最近的建筑 | 主人选择建筑后点击对应按钮 |

主人有初始物资，访客只有基础装备和金币。建筑、果丛和资源共享，种植与建筑管理需要主人权限。交易、建造和采集仍有距离限制。Godot 支持快捷栏与瞄准。当前跨星球旅行和完整设施管理界面尚未接入联机协议。世界由服务端定期保存，客户端断开会触发保存。

## 数据与时序

服务器将连接绑定到独立角色，每次重连生成新会话。序号在该会话内单调递增。客户端只能发输入和业务请求，角色、目标合法性、资产与命中由现有 C++ 系统决定。输入成功仅代表入队。服务器每 20 ms 推进一次，每两步按接收方发送到期的角色状态、共享世界、命中反馈和本人的背包与金币。客户端立即预测自己的地面移动，按服务端确认序号重放未确认输入，小偏差平滑收敛。桌面预测复用 C++ 固定步运动控制器与独立 Jolt 碰撞世界；服务器仍裁决动作准入、碰撞、台阶、重力、动作根运动和命中。断流最多预测 250 ms。其他角色按服务器 tick 缓冲播放，目标缓冲随到包抖动在 100–240 ms 之间调节。慢连接可跳过快照和瞬时特效，后续快照恢复当前状态。

Godot 在构建后按装备、挂点与动画导出 65 个局部姿态。服务端在启动时校验必需轨迹，缺失或无效时退出。战斗时按最近采样还原姿态，原执行器连接相邻位置做扫掠。脊柱偏转使用近似计算，斜坡或大角度瞄准时可能与客户端骨架存在偏差。

### 距离订阅

每颗活动星球共享一个空间哈希。玩家、NPC 和动物按地表弧长订阅，设置在 `templates/network_interest.yaml`，服务端启动时读取。

| 接收者与角色的关系 | 默认角色状态频率 |
| --- | --- |
| 本人、当前交战对象或 30 米内 | 25 Hz，本人另有 50 Hz 位置确认 |
| 30 至 80 米 | 10 Hz |
| 80 至 150 米 | 5 Hz |
| 已订阅，150 至 165 米 | 保持 5 Hz |
| 超过 165 米 | 可靠离场，交战对象例外 |

可靠帧用 `entered` 和完整角色行建立基线（角色行 11 项，末项为相对接收者可攻击标记），后续只发到期行，`left` 明确移除。命中双方额外保留两秒。TCP/WebSocket 与 UDP/WebRTC 共用接收者的订阅名单；`players` 表示已订阅的在线玩家，`online_count` 是本星球全部在线人数。密集区域默认每个客户端每次可靠帧最多 64 个角色，每模拟步最多 32 个远端玩家位置包，超额时延后更新。建筑、资源和飞行中的箭矢继续通过共享世界快照发送。

运行 `ctest --preset dev -R nautilus.interest -V` 可验证弧长边界、滞回、交战优先和 32/128/512 角色分散与聚集时的更新预算。`lan_test.py` 另用短半径测试场景验证真实 TCP 和 UDP 上的离场、重新入场及基线恢复。

## 验收

```bash
python3 games/nautilus/tests/lan_test.py "$S" "$P/data" "$B/poses.txt" "$GODOT" "$P"
```

测试启动临时进程，检查无效码、重复登录、共享采集、建筑权限、物品隔离、重复交易、断线恢复和非法命令。另用临时敌对场景验证主人离线后访客的真实命中。最后启动两个无窗口 Godot 进程，从键鼠事件验证访客按镜头横移、攻击、格挡与翻滚，并检查双方都看到起跳和落地。省略最后两个参数只运行服务器测试。


### 原生动作预测（共享架构 P2）

Godot 本机角色与权威角色直接运行同一个 `ActionSystem`、`StateController`、`ActorInputController`、`AbilityActions` 和 `EquipmentActions`。客户端从 `actor_simulation` 恢复实际动作组、实例序号、未执行命令、缓冲、装备事实、状态效果、体力预算、接敌目标与剩余距离、攻击朝向和瞄准射线（当前格式 v2）；`rules_revision` 绑定对应服务端 YAML 版本。原生预测使用同一配置加载器和独立规则包。客户端无真实资产或伤害写入端口；预测体力仅为本地估计。装备到提交边界等待权威结果；已知显式敌对目标使用相同的近战准入、接敌与攻击转向规则，未知事实不伪造权限。未确认采集目标和最终准星命中几何仍由权威决定。

脚本只保存原始输入与 ACK，固定步调用 C ABI，再将 C++ 输出帧转换为动画。已移除候选准入网络表、独立客户端攻击采样、旧动作预播分支和旧 Godot 运动 Provider。远端只插值服务端采样，不运行第二套动作状态机。

### 弱网移动验证

使用同一个构建的服务端、数据、轨迹、Godot 和项目路径运行：

```bash
python3 games/nautilus/tests/weak_link_test.py "$S" "$P/data" "$B/poses.txt" "$GODOT" "$P"
```

测试通过两个 TCP 会话驱动正式移动表现脚本。每方向基础延迟 50 ms，叠加均匀 ±10 ms 抖动，每个最多 1460 字节的数据段以 1% 概率模拟丢失，每次重传等待一个 RTT，并维持 TCP 顺序。三组种子分别检查输入当帧响应、远端连续停顿、撞墙后的显示偏差和停步收敛。结果衡量角色坐标，不包含显示器输入延迟、GPU 帧率或真实 TCP 拥塞控制。

网页回归使用 `node adapters/threejs/nautilus/browser-smoke.cjs build/web/deps`。提供环境变量 `NAUTILUS_WEB_TICKET` 和 `NAUTILUS_WEB_ADDRESS` 时，测试会额外通过真实宿主加入两次，在每次连接中提交移动并退出。

### 实时传输

TCP 登录成功后的首份地图包含本次连接的随机移动通道凭证。Godot 客户端探测同一地址和端口的 UDP，收到回包后切换连续移动和连续瞄准。服务端按模拟 tick 下发玩家位置；独立角色数据报避免把整张地图塞进 UDP。世界快照仍携带校准位置、装备、动作和其他完整状态。攻击、跳跃、停止、切换装备、交易与建造留在可靠连接。客户端和服务端分别丢弃过时的位置与连续输入。实时链路无回包约 500 ms 后客户端恢复可靠发送，连接仍可继续探测。

浏览器通过已有 WebSocket 协商 WebRTC，使用无序、零重传的 DataChannel 传输同样的移动包。宿主在本机转发给同一权威进程。配置宿主构建前手动解压官方 [webrtc-native 1.2.2-stable GDExtension](https://github.com/godotengine/webrtc-native/releases/tag/1.2.2-stable) 到 `build/deps/webrtc/`，使其中存在 `addons/webrtc_native/webrtc_native.gdextension`，然后重新运行 CMake 配置和 Godot 构建。也可用 `GAMEKIT_WEBRTC_DIR` 指定其他解压目录。未安装插件、浏览器不支持或 ICE 不通时游戏继续使用 WebSocket。公网反向代理只负责信令；ICE 还需要可达的网络路径。宿主可通过 `NAUTILUS_STUN_URL` 指定 STUN 服务，当前版本面向局域网。

弱网测试依次让同一场景走纯 TCP 和分流链路。每方向延迟 50±10 ms，TCP 模拟 1% 丢段等待重传，UDP 模拟 1% 独立丢包并允许乱序。分流用例验证两个玩家确实持续通过 UDP 发移动，并用远端插值缓冲接收队友位置。

在仓库根目录可用以下命令准备宿主依赖。

```bash
curl -fL https://github.com/godotengine/webrtc-native/releases/download/1.2.2-stable/godot-extension-webrtc_native.zip -o /tmp/nautilus-webrtc.zip
echo "98e9446921740d995bd9ca1be48798dc3c2ceed51e044a25ce18b3cff11f56e5  /tmp/nautilus-webrtc.zip" | sha256sum -c - && unzip -oq /tmp/nautilus-webrtc.zip -d build/deps/webrtc
```

### 原生预测场景（P1/P2）

桌面客户端与权威角色通过 `ActorSimulation::step` 共用完整的 50Hz 角色固定步，统一推进输入、状态效果、换装、姿态、速度、蓄力、击退、Jolt 位移、能力时钟及收招，并使用同一 `PlanetCollisionScene`。服务端保留全体角色的阶段屏障与轮换顺序，在能力推进后提交投射物与世界效果，再收招；预测只传入一个角色和独立物理场景。接敌、攻击朝向和预算消费已迁入共享运动阶段，普通移动、接敌、闪避与已知击退合并为每 tick 一次 Jolt 提交。目标查询仅返回局部只读事实，权威效果端口不再直接推进人形位置。地形与静态障碍的几何定义两端一致，建筑变化及可见角色碰撞代理随快照更新。武装人形 NPC 与在线玩家使用同一 Jolt 后端；轻量动物和不启用 Jolt 的原生构建保留有明确用途的参考移动器，网页仍是网络轻客户端。

完整可靠快照携带 `actor_simulation`、`rules_revision`、`ack`、`reliable_ack` 和同 tick 表现帧。两路 ACK 分别确认连续输入与离散命令；快位置包仅用于空间采样，不单独替换本机动作/运动基线。预测最多前进 250ms，接收权威状态后重放剩余原始命令。瞄准使用最近一次本地射线进行预览，真实首次接触由权威几何查询裁决；通用网络时间线及插值重构不属于本次运动规则迁移。

原生对照测试从真实 Game 快照初始化一次预测实例，再将同样的原始输入交给两端，比较位置、朝向、跳跃、闪避、攻击阶段和实例序号，不再由测试手工指定动作准入或姿态。执行：

```bash
ctest --test-dir "$B" -R 'nautilus\.(planet_motion|motion_prediction|planet_physics|jolt_platform)$' -V
"$GODOT" --headless --path "$P" --editor --import
"$GODOT" --headless --path "$P" --script res://lan/weak_link_test.gd -- --motion-only
```

完整验收仍要求 Godot 导入、LAN、弱网、战斗与性能回归实际通过，不以原生测试代替真实客户端验收。
