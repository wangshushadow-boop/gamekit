#!/usr/bin/env bash
# native：原生构建测试；web：网页构建测试；all：全部（默认）。
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
mode="${1:-all}"
case "$mode" in native|web|all) ;; *) echo "用法: $0 [native|web|all]"; exit 2;; esac
jobs="${JOBS:-$(nproc)}"
if [[ "$mode" != web ]]; then
    cmake --preset dev
    cmake --build --preset dev -j"$jobs"
    ctest --preset dev
fi
if [[ "$mode" != native ]]; then
    if ! command -v emcmake >/dev/null; then
        sdk="${EMSDK_DIR:-$HOME/emsdk}"
        [[ -f "$sdk/emsdk_env.sh" ]] || { echo "请先运行 scripts/setup.sh --web"; exit 1; }
        # SDK 脚本可能读取未定义变量。
        set +u; source "$sdk/emsdk_env.sh"; set -u
    fi
    command -v npm >/dev/null || { echo "请安装 Node.js/npm"; exit 1; }
    emcmake cmake -S adapters/threejs -B build/web -DCMAKE_BUILD_TYPE=Release
    cmake --build build/web -j"$jobs"
    npm install --prefix build/web/deps --no-save --no-package-lock three@0.170.0
    mkdir -p build/web/site/vendor
    cp build/web/deps/node_modules/three/build/three*.js build/web/site/vendor/
    cp build/web/deps/node_modules/three/LICENSE build/web/site/vendor/three-LICENSE.txt
    mkdir -p build/web/site/vendor/addons/{loaders,utils,libs}
    cp build/web/deps/node_modules/three/examples/jsm/loaders/GLTFLoader.js build/web/site/vendor/addons/loaders/
    cp build/web/deps/node_modules/three/examples/jsm/utils/{BufferGeometryUtils,SkeletonUtils}.js build/web/site/vendor/addons/utils/
    cp build/web/deps/node_modules/three/examples/jsm/libs/meshopt_decoder.module.js build/web/site/vendor/addons/libs/
    python3 scripts/fetch_nautilus_art.py --output build/web/site/nautilus/art
    node adapters/threejs/smoke.cjs build/web/site
    node adapters/threejs/inventory-smoke.cjs build/web/site
    node adapters/threejs/equipment-smoke.cjs build/web/site
    node adapters/threejs/combat-smoke.cjs build/web/site
    node adapters/threejs/ai-smoke.cjs build/web/site
    node adapters/threejs/economy-smoke.cjs build/web/site
    node examples/nautilus/wasm-smoke.cjs build/web/site
fi
