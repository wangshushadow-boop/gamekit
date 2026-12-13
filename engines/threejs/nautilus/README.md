# Nautilus 网页客户端

在仓库根目录运行 `./scripts/linux/build.sh web` 和 `./scripts/linux/run_web.sh`，打开 http://localhost:8080/nautilus/ 。网页使用 Three.js 绘制服务端发送的地形、玩家、NPC 和建筑，在星图中选择目的地即可前往该星球，与同处一地的玩家移动、战斗和交易。角色进度保存在房主机器上。

房主使用 Godot 默认启动或独立的 `--server` 入口。网页填写房主的 WebSocket 地址和网页加入码，连接步骤见[联机说明](../../../games/nautilus/README.md#开始游玩)。

登录后按默认键 F10 或点击「按键设置」可改键。保存的整套个人布局仅在当前浏览器生效，优先于房主默认值。选择「恢复默认」再保存可继续跟随房主。每个动作最多绑定两键，按住任一键即可持续生效。太空中跳跃和蹲下分别控制上升和下降。Godot 使用独立的默认键位。

## 会话配置

协议版本为 6。初次登录、迟加入和重连时，服务端通过可靠帧的 `live_rules` 发送当前完整配置。后续只发送有变更的完整文档，以 `rules_revision` 区分版本。网页仅解码下表三份 UTF-8 十六进制文档，均使用带整行注释的 JSON 兼容 YAML。首包不完整会停止登录，增量校验失败时保留上次配置并显示原因。

| 文档 | 在线生效范围 |
| --- | --- |
| [config/input.yaml](../../../games/nautilus/config/input.yaml) | 更新默认键位和名称，释放旧按键。打开的按键设置保留已修改的草稿 |
| [threejs/camera.yaml](config/camera.yaml) | 地表镜头、缩放、星图比例、远景切换和淡入淡出 |
| [config/presentation.yaml](../../../games/nautilus/config/presentation.yaml) | 已加载模型的尺寸、朝向、握点、装备部件和建筑预设 |

太空、室内和副本使用独立视图，返回地表时加载最新地表表现。更换资源 ID、场景素材、骨骼节点或动画片段需重新构建并发布站点，刷新页面后重连。网络部署参数 `config/webrtc.json` 在加载页面时读取。

在仓库根目录运行以下测试。

```sh
node engines/threejs/nautilus/live-rules-smoke.mjs
node engines/threejs/common/input/bindings-smoke.mjs
node engines/threejs/nautilus/lod-smoke.cjs
```
