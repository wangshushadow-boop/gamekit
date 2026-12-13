#!/usr/bin/env bash
# 只检查本地环境；缺少依赖时打印手动安装命令，绝不自动下载。
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
mode="${1:---native}"
case "$mode" in --native|--web|--all) ;; *) echo "用法: $0 [--native|--web|--all]"; exit 2;; esac
missing=0
need(){ if ! command -v "$1" >/dev/null 2>&1; then printf '缺少 %s，请手动执行：\n  %s\n' "$1" "$2" >&2; missing=1; fi; }
apt_cmd='sudo apt install -y git build-essential cmake libyaml-cpp-dev libssl-dev libsqlite3-dev zlib1g-dev python3 curl ca-certificates'
need cmake "$apt_cmd"
need make "$apt_cmd"
need python3 "$apt_cmd"
if [[ "$mode" != --web ]]; then
    need cc "$apt_cmd"
    need c++ "$apt_cmd"
    if command -v cmake >/dev/null && command -v c++ >/dev/null; then
        if ! cmake --find-package -DNAME=yaml-cpp -DCOMPILER_ID=GNU -DLANGUAGE=CXX -DMODE=EXIST >/dev/null 2>&1; then
            echo '缺少原生 yaml-cpp 开发库，请手动执行：sudo apt install -y libyaml-cpp-dev' >&2
            missing=1
        fi
    fi
fi
if [[ "$mode" != --native ]]; then
    export PATH="$PWD/build/deps/linux/sdk/bin:$PATH"
    need flatc 'cmake --build build/deps/linux/fb-build --target install （首次配置见 scripts/local-dependencies.md）'
    wire=build/web/wire/node_modules
    if [[ ! -x "$wire/.bin/esbuild" || ! -f "$wire/flatbuffers/package.json" || ! -f "$wire/fflate/package.json" ]]; then
        echo '网页网络依赖不完整，请手动执行：npm install --prefix build/web/wire --no-save --no-package-lock esbuild@0.25.12 flatbuffers@25.2.10 fflate@0.8.2' >&2
        missing=1
    fi
    sdk="${EMSDK_DIR:-$HOME/emsdk}"
    # 加载已激活的本地 SDK 环境，不调用 install / activate。
    if ! command -v emcmake >/dev/null && [[ -f "$sdk/emsdk_env.sh" ]]; then
        set +u
        source "$sdk/emsdk_env.sh" >/dev/null 2>&1 || true
        set -u
    fi
    if ! command -v emcmake >/dev/null || ! command -v emcc >/dev/null || ! emcc --version >/dev/null 2>&1; then
        echo '缺少可用的 Emscripten SDK，请手动执行：' >&2
        if [[ ! -f "$sdk/emsdk" ]]; then
            printf '  git clone --branch 4.0.15 https://github.com/emscripten-core/emsdk.git %q\n' "$sdk" >&2
        fi
        printf '  %q install 4.0.15\n  %q activate 4.0.15\n  source %q\n' "$sdk/emsdk" "$sdk/emsdk" "$sdk/emsdk_env.sh" >&2
        missing=1
    fi
    need node 'sudo apt install -y nodejs npm'
    if [[ -n "${EMSDK_NODE:-}" && ! -x "$EMSDK_NODE" ]]; then
        printf 'SDK 自带 Node.js 缺失：%s\n请手动执行：\n  %q install 4.0.15\n  %q activate 4.0.15\n' "$EMSDK_NODE" "$sdk/emsdk" "$sdk/emsdk" >&2
        missing=1
    fi
    # 优先复用旧 FetchContent 源码缓存；新环境可手动准备到 build/deps。
    yaml_dir="${YAML_CPP_SOURCE_DIR:-}"
    if [[ -z "$yaml_dir" ]]; then
        for path in build/deps/yaml-cpp build/web/_deps/yaml_cpp-src; do
            if [[ -f "$path/CMakeLists.txt" ]]; then yaml_dir="$path"; break; fi
        done
    fi
    if [[ ! -f "$yaml_dir/CMakeLists.txt" || ! -f "$yaml_dir/include/yaml-cpp/yaml.h" ]]; then
        echo '缺少 WASM 所需的 yaml-cpp 源码，请在仓库根目录手动执行：' >&2
        echo '  mkdir -p build/deps' >&2
        echo '  git clone --depth 1 --branch 0.8.0 https://github.com/jbeder/yaml-cpp.git build/deps/yaml-cpp' >&2
        echo '  export YAML_CPP_SOURCE_DIR="$PWD/build/deps/yaml-cpp"' >&2
        missing=1
    fi
    three=build/web/deps/node_modules/three
    if ! command -v node >/dev/null || ! node -e 'const p=require("./build/web/deps/node_modules/three/package.json");if(p.version!=="0.170.0")process.exit(1)' >/dev/null 2>&1 ||
       [[ ! -f "$three/build/three.module.js" || ! -f "$three/LICENSE" ||
          ! -f "$three/examples/jsm/loaders/GLTFLoader.js" || ! -f "$three/examples/jsm/loaders/DRACOLoader.js" ||
          ! -f "$three/examples/jsm/libs/draco/gltf/draco_decoder.js" || ! -f "$three/examples/jsm/libs/draco/gltf/draco_decoder.wasm" ||
          ! -f "$three/examples/jsm/libs/draco/gltf/draco_wasm_wrapper.js" ||
          ! -f "$three/examples/jsm/utils/BufferGeometryUtils.js" ||
          ! -f "$three/examples/jsm/utils/SkeletonUtils.js" ||
          ! -f "$three/examples/jsm/libs/meshopt_decoder.module.js" ]]; then
        echo '缺少完整的 Three.js 0.170.0，请在仓库根目录手动执行：' >&2
        echo '  npm install --prefix build/web/deps --no-save --no-package-lock three@0.170.0' >&2
        missing=1
    fi
    if command -v python3 >/dev/null; then
        python3 scripts/prepare_nautilus_art.py --check || missing=1
    fi
fi
if ((missing)); then echo '依赖检查未通过。请手动准备上述依赖后重试。' >&2; exit 1; fi
echo "本地依赖检查通过 ($mode)，没有执行下载。"
