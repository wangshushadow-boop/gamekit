# Nautilus 网页客户端

在仓库根目录运行 `./scripts/build.sh web` 和 `./scripts/run_web.sh`，打开 http://localhost:8080/nautilus/ 。网页使用 Three.js 绘制服务端发送的地形、玩家、NPC 和建筑，在星图中选择目的地即可前往该星球，与同处一地的玩家移动、战斗和交易。角色进度保存在房主机器上。

房主使用 Godot 默认启动或独立的 `--server` 入口。网页填写房主的 WebSocket 地址和网页加入码，连接步骤见[联机说明](../../../games/nautilus/README.md#开始游玩)。
