# Nautilus · Three.js 最终产品

这里是可构建、部署、运行的 Nautilus 网页实现。C++ 游戏规则位于 [games/nautilus](../../../games/nautilus/README.md)，不在 JavaScript 重写权威业务。共用资源由 [assets](../../../assets/README.md) 管理，游戏表现配置在 games/nautilus/templates/presentation.yaml。

仓库根目录运行：

```bash
./scripts/build.sh web
./scripts/run_web.sh
```

访问 http://localhost:8080/nautilus/ 。构建前只检查本地依赖，缺失时提示手动下载命令，不自动下载。原网址保持不变，当前存档与旧开发版不兼容。

```bash
node adapters/threejs/nautilus/wasm-smoke.cjs build/web/site
node adapters/threejs/nautilus/browser-smoke.cjs build/web/deps
```

浏览器测试需要已安装 Playwright、Chromium 和本地站点。

星图及天气使用游戏级 C API，JS 仅显示目录、读取快照、提交旅行命令与保存文本。仅使用当前 nautilus.world 宇宙存档，不读历史开发版存档；不匹配时重新开始。Draco 解码器随本地 Three.js 发布，构建无下载。

## 连续星球 / 宇宙视角

滚轮调整目标相机距离，对数空间阻尼平滑推进，右键拖动环视。「宇宙视角」自动拟合目录范围，「回到地表」平滑返回角色。始终使用同一相机和场景。其他星球由 C++ 真实目录坐标映射到当前星球中心相对空间，不随相机移动；视野内且未被当前星球遮挡的星球在近景也可见。按投影直径从低模球体渐变为有光晕的亮点，最小像素大小防止远处星球完全消失。当前星球保留真实地形，人物、建筑、植被和天气远景渐隐；只有实际访问目标星球才生成完整地形。远处球体为程序化风格代理，不保证与真实地形逐像素一致。点击天体打开已有访问/认领界面，二维星图仍可作为筛选入口。所有相机和 LOD 参数在 config/camera.yaml（JSON 兼容 YAML）中；渲染比例不修改 C++ 坐标。相对原点足以支持当前有限宇宙，未引入无限宇宙的动态原点重定位或真实物理飞行。

`node adapters/threejs/nautilus/lod-smoke.cjs` 检查投影、光点下限、过渡及拟合；浏览器回归验证坐标一致性、缩放、星球点击与返回地表。

角色使用 presentation.yaml 的 rig 配置明确指定根骨骼和主手挂点。导入时卸下原始模型的手持道具；水平旋转轴取根骨骼而非所有装备的包围盒中心；动画水平根位移由适配层消除，移动由 C++ 权威驱动。主手工具只在对应骨骼上实例化一次，跟随骨骼动画，装备状态决定表现。当前握持偏移可通过 grip_offset_m 与 grip_rotation_rad 调整。

## 响应式 HUD

`ui/layout.js` 使用 ResizeObserver 读取实际游戏窗口尺寸，`ui/panels.js` 管理小窗口的工作台与商店互斥展开，`ui/responsive.css` 统一分配 HUD 网格空间。宽度至少 1000px 且高度至少 650px 时使用完整桌面布局；否则自动切换为紧凑布局，首次进入紧凑模式默认关闭次要面板。大窗口记住独立折叠状态，紧凑模式可以一次展开一个面板。面板只占用页头和底栏之间的可用空间，内容过多时内部滚动；画布始终覆盖整个游戏窗口。窄屏减少辅助键位提示，不缩小全部 UI。星球选择与星图也可滚动，宇宙视角隐藏地表面板和操作栏。所有 ID 与业务输入接口不变，不改变存档结构，无需新增依赖或下载。

现有 browser-smoke.cjs 调用 ui/layout-smoke.cjs，验证 1440×900、1024×680、920×628、800×450、640×360、390×844、360×640 七种窗口尺寸下的几何边界、按钮命中、折叠和面板滚动，以及窄屏星图返回。极小窗口及真实触屏手势仍需人工体验。
