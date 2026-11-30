# Three.js 角色测试场景

C++ 核心通过 Emscripten 编译成 WASM，真实 YAML 模板内嵌在 WASM 中。Three.js 仅负责占位方块渲染、输入及性能展示，不重写业务逻辑。暂不接入美术模型、AI、战斗或服务端。

## 本地运行

安装并激活 Emscripten SDK（CI 固定使用 4.0.15），另需 CMake、Git、Node.js/npm、Python 3。仓库根目录运行：

```bash
emcmake cmake -S adapters/threejs -B build/web -DCMAKE_BUILD_TYPE=Release
cmake --build build/web -j
npm install --prefix build/web/deps --no-save --no-package-lock three@0.170.0
mkdir -p build/web/site/vendor
cp build/web/deps/node_modules/three/build/three*.js build/web/site/vendor/
cp build/web/deps/node_modules/three/LICENSE build/web/site/vendor/three-LICENSE.txt
node adapters/threejs/smoke.cjs build/web/site
python3 -m http.server 8080 --directory build/web/site
```

浏览器打开 http://localhost:8080 。支持 100 / 1000 / 10000 个角色、选中角色、扣血/回血、属性加成及移动。需 WebGL 2。页面不需要外部 CDN。

## 批量接口

demo_read 一次返回连续 Float32 缓冲区；每行 11 项：id、类型(0 步兵/1 弓兵)、x、y、z、yaw_rad、health、max_health、stamina、attack、alive。JS 立即复制，不保留 WASM 内存视图；缓冲区仅有效至下次读取/重置。ID 限制在当前演示会话内 1–10000，操作使用快照行索引（从 0 起）。此为测试接口，不承诺通用稳定 ABI。

页面显示创建、读取及复制、实例数据更新耗时和 FPS。实例数据更新时间不是 GPU 渲染耗时。30 次基准只测读取及复制。Node smoke 检查三个规模的字段、属性修正、死亡与位姿，不代替浏览器 WebGL 测试。

## GitHub Actions / Pages

工作流会编译原生库、运行 CTest、构建 WASM、运行 Node smoke 和无头 Chromium 页面测试，产物为 gamekit-web。若要公开网页，在 Settings → Pages → Build and deployment → Source 选择 GitHub Actions，然后在 Actions 手动运行 Character web demo 并勾选 deploy_pages。部署成功后地址为 https://wangshushadow-boop.github.io/gamekit/ 。首次配置前该地址不保证可用。
