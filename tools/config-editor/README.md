# Nautilus 网页调试与配置工具

## 调试业务逻辑

首次准备见[本地依赖](../../scripts/local-dependencies.md)。Windows 双击 [run_nautilus_dev.cmd](../../scripts/windows/run_nautilus_dev.cmd)，Linux 运行 `bash scripts/linux/run_nautilus_dev.sh`。启动器会检查依赖、构建游戏、启动本机世界并打开网页。输入角色名进入游戏，网页若显示「暂无在线玩家」，点「刷新」。通过不同角色名创建和切换本地角色，每个名字对应本机保管的一份独立登录凭证。

**开发与游玩共用世界和角色进度。** 建议先在「世界存档」点「创建快照」。调试命令会写入当前世界，配置页的「应用到会话」和「保存到项目」有各自独立的生效范围。

要同时调试两个角色，先在主窗口登录，再双击 [run_nautilus_guest.cmd](../../scripts/windows/run_nautilus_guest.cmd) 或运行 `bash scripts/linux/run_nautilus_guest.sh`，在副窗口输入不同角色名。点击网页右上角「刷新」，为两名玩家分别运行「多人会合」。副窗口只查询本机 28780 端口，主窗口退出后会断开。

| 入口 | 可验证的行为 |
| --- | --- |
| 场景预设 | 开阔地、怪物、装备、建造生产、交易、多人会合和太空。预设会依次执行真实命令，某步失败会列出已经生效的步骤 |
| 玩家与物品、实体 | 选择在线玩家，调整生命、发放金币与物品、重置任务和图鉴，查看或增减同场的非玩家角色。已发放的奖励会保留 |
| 传送与时间 | 按星球自动分线、按实例进入或指定坐标。地表使用归一化方向，其他场景使用局部坐标。时间只能前进，天气跳到下一次出现的时刻，所有玩家共用时钟 |
| 建造与生产 | 先领对应套件再建造。开始生产需要原料，推进完成后由玩家在游戏内领取 |
| 运行监控 | 页面可见时每两秒刷新宿主调度、存档和流量数据以及最近 50 条事件。主窗口用 F7 查看性能，用 F9 查看角色与场景。日志在 `build/server/dev.log` 和 `build/godot/dev.log`，Linux 客户端使用 `build/godot-linux/dev.log` |
| 世界存档 | 在线创建一致性快照。关闭游戏后单独运行 [Windows 工具](../../scripts/windows/run_nautilus_config.cmd) 或 `bash scripts/linux/run_nautilus_config.sh`，可按种子新建或恢复。替换已有世界前须确认，工具首先自动备份原库 |

快照保存在存档旁的 `nautilus-online.sqlite3.snapshots/`。快照不包含客户端身份文件或项目 YAML。调试仅允许同一 Linux 用户通过本机通道执行。关闭游戏后，启动器会回收服务端和网页工具。普通游玩时仍可使用配置页。

## 第一次使用

Windows 开发机装好下方依赖后，双击 [run_nautilus_config.cmd](../../scripts/windows/run_nautilus_config.cmd)。它会在 WSL 中启动配置工具、尝试连接本机游戏服并打开默认浏览器。浏览器没有自动打开时，复制终端显示的完整本机链接。链接含临时管理令牌，请勿转发或放进截图。关闭终端即可停止配置工具，游戏服仍然运行。

1. 想边玩边调整时，先启动本机世界，再打开工具。左下角应显示会话在线。没开游戏也能离线编辑。先打开了离线工具时，在启动游戏后重新打开工具。
2. 首页默认打开「移动与物理」的「常用调参」。找到冲刺速度，拖动滑条或直接输入数值。可以撤销，也可以重置单个字段。想改对象 ID、增删数组项或检查版本号时，切换到「完整字段」。
3. 想在游戏里试用，选择「应用到会话」并确认。想把内容保留下来，另选「保存到项目」。两项操作相互独立。重新构建游戏包后，项目文件才会成为随包默认值。

| 想做什么 | 去哪里找 |
| --- | --- |
| 调整野兽生命值 | 怪物与动物 → 壳角兽 → 生命上限。修改继承值会为当前种类创建覆盖，恢复继承后再次跟随父模板 |
| 改变采集后的恢复时间 | 世界生成 → 资源恢复。已经在倒计时的节点沿用原时间 |
| 更改新玩家的初始金币 | 经济与交易 → 玩家初始金币。已有角色的钱包保持不变 |
| 调整网页镜头 | 客户端 · Three.js → 镜头与远景 |
| 更改桌面版双击间隔 | 客户端 · Godot → 输入行为 |

完整的[游戏文件目录](../../games/nautilus/config/README.md)和[生效规则](../../games/nautilus/docs/configuration.md)说明了每份 YAML 的用途。网页管理 34 份游戏配置、5 份 Godot 配置和 1 份 Three.js 镜头配置。个人键位仍在各自的游戏设置中修改。

## 环境准备

使用 Python 3.10 及以上版本、PyYAML 6 和项目已有的 C++20 构建环境。Linux 或 WSL 下如果缺少 PyYAML，可手动执行 `sudo apt install python3-yaml`。从仓库根目录构建离线校验器，首次准备和业务规则变更后各执行一次。

```sh
cmake --preset dev
cmake --build --preset dev --target nautilus_config_check nautilus_world_tool -j 6
```

在线使用需要在运行 [Nautilus 服务端](../../games/nautilus/README.md) 的 Linux 或 WSL 中，以相同系统用户启动工具。游戏协议已升级到 **6**，服务端、数据目录和所有客户端需一起重新构建。具体步骤见 [Godot](../../engines/godot/nautilus/README.md) 和 [Three.js](../../engines/threejs/nautilus/README.md)。

## 命令行启动

以下命令任选一条。只在需要写回开发项目时加 `--write-project`。使用其他构建目录时，`--checker` 可指定校验器的可执行文件路径。

```sh
# 自动检测本机默认世界，允许写入当前开发项目
python3 -B tools/config-editor/server.py --local --write-project

# 离线编辑，浏览器不会连接游戏服
python3 -B tools/config-editor/server.py --write-project

# 仅调整指定运行中世界，关闭项目写入
python3 -B tools/config-editor/server.py --server-port 28777
```

默认监听 `127.0.0.1:8765`，可用 `--port` 改变网页端口。浏览器通过同源 HTTP API 访问管理工具，服务端使用同用户 Unix 套接字，玩家加入码没有调参权限。每次启动都会生成新令牌，网页读完后会清除地址中的令牌。只在受信任的管理网络开放远程访问。非本机监听必须配置 TLS 且禁止写回源码。

```sh
python3 -B tools/config-editor/server.py --server-port 28777 \
  --listen 192.168.1.10 --cert /path/admin.crt --key /path/admin.key
```

## 编辑和校验

- 浏览器中的修改先进入草稿。每个文件在当前页面保留最近 50 个版本。刷新网页会丢弃草稿，撤销已发布的修改需要重新应用或保存还原后的内容。
- 结构化编辑按原文位置替换，保留周围的注释和顺序。继承的映射可按字段覆盖，数组整体替换。增加种类时可以复制数组末项再改 ID。跨文件变更应先保存被引用的对象，再保存引用方。
- 每次提交一份文档。在线校验走运行中世界的限制，离线校验和保存使用独立临时目录完整装配项目。结构改动在在线校验中可能被拒绝，可保存到项目，重新构建并创建相应会话或世界。建筑与美术资源还需通过引擎构建检查。
- 工具启动时的快照用于重置。遇到版本冲突时选「刷新」，对比新版本和草稿，合并后再提交。源文件仅允许写入配置目录清单内的文件，写入前复核原文，临时文件与目标文件同目录。
- 文件大小上限 96 KiB，联机配置原文合计上限 320 KiB。保留 UTF-8 和中文注释，客户端配置使用带整行注释的 JSON 兼容 YAML。显式 YAML 标签、锚点和别名不在支持范围内。

## 开发验证

```sh
python3 -B -m unittest discover -s tools/config-editor -v
node --test tools/config-editor/web/*.test.mjs
python3 -B scripts/test_nautilus_launch.py
node engines/threejs/nautilus/live-rules-smoke.mjs
```

HTTP 测试使用临时项目副本。联机首包、增量、失败回滚、太空重连和迟加入验证见 [WebRTC 测试](../../games/nautilus/tests/lan_test.py)。

测试需在 PATH 中提供 flatc 25.2.10，并在 Linux 或 WSL 的测试环境中安装 aiortc、websockets（提供 asyncio.client）、PyYAML 和 flatbuffers 25.2.10。Linux 客户端将轨迹文件替换为 `build/godot-linux/lan-poses.txt`。

```sh
export PATH="$PWD/build/deps/linux/sdk/bin:$PATH"
python3 -B games/nautilus/tests/lan_test.py \
  build/server/games/nautilus/nautilus_server build/server/games/nautilus/data \
  build/godot/lan-poses.txt
python3 -B games/nautilus/tests/admin_session_test.py \
  build/server/games/nautilus/nautilus_server build/server/games/nautilus/data \
  build/godot/lan-poses.txt build/native/games/nautilus/nautilus_world_tool
```
