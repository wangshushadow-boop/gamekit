#!/usr/bin/env bash
# 仅使用已安装工具和本地依赖；native / web / all（默认）。
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
mode="${1:-all}"
case "$mode" in native|web|all) ;; *) echo "用法: $0 [native|web|all]"; exit 2;; esac
# 在编译前一次性提示所有缺失依赖，不执行安装。
bash scripts/linux/setup.sh "--$mode"
jobs="${JOBS:-$(nproc)}"
if [[ "$mode" != web ]]; then
    cmake --preset dev
    cmake --build --preset dev -j"$jobs"
    ctest --preset dev
fi
if [[ "$mode" != native ]]; then
    export PATH="$PWD/build/deps/linux/sdk/bin:$PATH"
    if ! command -v emcmake >/dev/null; then
        sdk="${EMSDK_DIR:-$HOME/emsdk}"
        set +u; source "$sdk/emsdk_env.sh"; set -u
    fi
    # 根工程单独使用 cmake 目录，站点与本地依赖缓存保持独立。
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
    node engines/threejs/tests/character-smoke.cjs build/web/site
    node engines/threejs/tests/inventory-smoke.cjs build/web/site
    node engines/threejs/tests/equipment-smoke.cjs build/web/site
    node engines/threejs/tests/spatial-smoke.cjs build/web/site
    node engines/threejs/tests/combat-smoke.cjs build/web/site
    node engines/threejs/tests/ai-smoke.cjs build/web/site
    node engines/threejs/tests/economy-smoke.cjs build/web/site
    node engines/threejs/nautilus/lod-smoke.cjs
fi
