# Nautilus · Three.js 最终产品

这里是可构建、部署、运行的 Nautilus 网页实现。C++ 游戏规则位于 [games/nautilus](../../../games/nautilus/README.md)，不在 JavaScript 重写权威业务。共用资源由 [assets](../../../assets/README.md) 管理，游戏表现配置在 games/nautilus/templates/presentation.yaml。

仓库根目录运行：

```bash
./scripts/build.sh web
./scripts/run_web.sh
```

访问 http://localhost:8080/nautilus/ 。构建前只检查本地依赖，缺失时提示手动下载命令，不自动下载。原有存档地址和格式保持不变。

```bash
node adapters/threejs/nautilus/wasm-smoke.cjs build/web/site
node adapters/threejs/nautilus/browser-smoke.cjs build/web/deps
```

浏览器测试需要已安装 Playwright、Chromium 和本地站点。

星图及天气使用游戏级 C API，JS 仅显示目录、读取快照、提交旅行命令与保存文本。旧 nautilus.island.v1 存档可迁移，新的 nautilus.universe.v1 继续使用相同站点。Draco 解码器随本地 Three.js 发布，构建无下载。
