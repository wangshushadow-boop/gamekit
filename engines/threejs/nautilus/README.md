# Nautilus 网页客户端

在仓库根目录运行 `./scripts/build.sh web` 和 `./scripts/run_web.sh`，打开 http://localhost:8080/nautilus/ 。网页使用 Three.js 绘制服务端发送的地形、玩家、NPC 和建筑，在星图中选择目的地即可前往该星球，与同处一地的玩家移动、战斗和交易。角色进度保存在房主机器上。

房主使用 Godot 默认启动或独立的 `--server` 入口。网页填写房主的 WebSocket 地址和网页加入码，连接步骤见[联机说明](../../../games/nautilus/README.md#开始游玩)。

网页从 [input.yaml](../../../games/nautilus/config/input.yaml) 读取默认键位。登录后按 F10 或点击「按键设置」可改键，保存后只影响当前浏览器。每个动作最多绑定两键，按住任一键即可持续生效。太空中跳跃和蹲下分别控制上升和下降。Godot 使用独立的默认键位。

在仓库根目录执行 `node engines/threejs/common/input/bindings-smoke.mjs` 可检查输入配置、改键和按下松开事件。
