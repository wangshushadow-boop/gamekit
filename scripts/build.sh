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
    emcmake cmake -S adapters/threejs -B build/web -DCMAKE_BUILD_TYPE=Release
    cmake --build build/web -j"$jobs"
    three=build/web/deps/node_modules/three
    mkdir -p build/web/site/vendor/addons/{loaders,utils,libs}
    cp "$three"/build/three*.js build/web/site/vendor/
    cp "$three/LICENSE" build/web/site/vendor/three-LICENSE.txt
    cp "$three/examples/jsm/loaders/GLTFLoader.js" build/web/site/vendor/addons/loaders/
    cp "$three"/examples/jsm/utils/{BufferGeometryUtils,SkeletonUtils}.js build/web/site/vendor/addons/utils/
    cp "$three/examples/jsm/libs/meshopt_decoder.module.js" build/web/site/vendor/addons/libs/
    python3 scripts/prepare_nautilus_art.py --output build/web/site/nautilus/art
    node adapters/threejs/smoke.cjs build/web/site
    node adapters/threejs/inventory-smoke.cjs build/web/site
    node adapters/threejs/equipment-smoke.cjs build/web/site
    node adapters/threejs/combat-smoke.cjs build/web/site
    node adapters/threejs/ai-smoke.cjs build/web/site
    node adapters/threejs/economy-smoke.cjs build/web/site
    node examples/nautilus/wasm-smoke.cjs build/web/site
fi
