#!/usr/bin/env bash
# 仅使用已安装工具和本地依赖；native / web / all（默认）。
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
mode="${1:-all}"
case "$mode" in native|web|all) ;; *) echo "用法: $0 [native|web|all]"; exit 2;; esac
# 在编译前一次性提示所有缺失依赖，不执行安装。
bash scripts/setup.sh "--$mode"
jobs="${JOBS:-$(nproc)}"
if [[ "$mode" != web ]]; then
    cmake --preset dev
    cmake --build --preset dev -j"$jobs"
    ctest --preset dev
fi
if [[ "$mode" != native ]]; then
    if ! command -v emcmake >/dev/null; then
        sdk="${EMSDK_DIR:-$HOME/emsdk}"
        set +u; source "$sdk/emsdk_env.sh"; set -u
    fi
    # 新构建目录避免与旧 adapters/threejs 的 CMakeCache.txt 冲突。
    # 站点和原来的依赖缓存继续复用，不清理用户已有文件。
    emcmake cmake -S . -B build/web/cmake -DCMAKE_BUILD_TYPE=Release \
        -DGAMEKIT_WEB_SITE_DIR="$PWD/build/web/site" -DGAMEKIT_BUILD_GAMES=ON -DGAMEKIT_BUILD_EXAMPLES=ON
    cmake --build build/web/cmake -j"$jobs"
    three=build/web/deps/node_modules/three
    mkdir -p build/web/site/vendor/addons/{loaders,utils,libs/draco}
    cp "$three"/build/three*.js build/web/site/vendor/
    cp "$three/LICENSE" build/web/site/vendor/three-LICENSE.txt
    cp "$three"/examples/jsm/loaders/{GLTFLoader,DRACOLoader}.js build/web/site/vendor/addons/loaders/
    cp "$three"/examples/jsm/libs/draco/gltf/{draco_decoder.js,draco_decoder.wasm,draco_wasm_wrapper.js} build/web/site/vendor/addons/libs/draco/
    cp "$three"/examples/jsm/utils/{BufferGeometryUtils,SkeletonUtils}.js build/web/site/vendor/addons/utils/
    cp "$three/examples/jsm/libs/meshopt_decoder.module.js" build/web/site/vendor/addons/libs/
    python3 scripts/prepare_nautilus_art.py --output build/web/site/nautilus/art
    node examples/character/threejs/smoke.cjs build/web/site
    node examples/inventory/threejs/inventory-smoke.cjs build/web/site
    node examples/equipment/threejs/equipment-smoke.cjs build/web/site
    node examples/spatial/threejs/spatial-smoke.cjs build/web/site
    node examples/combat/threejs/combat-smoke.cjs build/web/site
    node examples/ai/threejs/ai-smoke.cjs build/web/site
    node examples/economy/threejs/economy-smoke.cjs build/web/site
    node adapters/threejs/nautilus/lod-smoke.cjs
fi
