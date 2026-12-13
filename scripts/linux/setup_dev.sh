#!/usr/bin/env bash
# 仅构建项目目标。SDK、依赖和原始资源由开发者提前准备。
set -euo pipefail
cd "$(dirname "$0")/../.."
case ${1:-} in ''|--server) ;; *) echo "用法: $0 [--server]" >&2; exit 2 ;; esac
bash scripts/linux/setup.sh --native
missing=0
require_file() {
    if [[ ! -f $1 ]]; then
        printf '缺少 %s，请手动执行：\n  %s\n' "$1" "$2" >&2
        missing=1
    fi
}
deps="$PWD/build/deps"
sdk="$deps/linux/sdk"
jolt="$deps/linux/jolt"
if ! python3 -B -c 'import sys, yaml; sys.exit(sys.version_info < (3,10) or int(yaml.__version__.split(".")[0]) < 6)' 2>/dev/null; then
    echo "需要 Python 3.10+ 和 PyYAML 6，请手动执行：sudo apt install python3 python3-yaml" >&2
    missing=1
fi
for header in sqlite3.h openssl/ssl.h zlib.h; do
    require_file "/usr/include/$header" 'sudo apt install libssl-dev libsqlite3-dev zlib1g-dev'
done
require_file "$sdk/bin/flatc" 'cmake --build build/deps/linux/fb-build --target install （首次配置见 scripts/local-dependencies.md）'
require_file "$sdk/lib/cmake/LibDataChannel/LibDataChannelConfig.cmake" 'cmake --build build/deps/linux/dc-build --target install （首次配置见 scripts/local-dependencies.md）'
require_file "$jolt/lib/cmake/Jolt/JoltConfig.cmake" 'cmake --build build/deps/linux/jolt-build --target install （首次配置见 scripts/local-dependencies.md）'
if [[ ${1:-} != --server ]]; then
    if ! command -v "${GODOT:-godot}" >/dev/null; then
        echo '请手动指定 Godot 4.7.2：export GODOT=/path/to/Godot_v4.7.2-stable_linux.x86_64' >&2
        missing=1
    fi
    if ! command -v node >/dev/null; then
        echo '缺少 Node.js，请手动执行：sudo apt install nodejs' >&2
        missing=1
    fi
    require_file "$deps/godot-cpp-10/CMakeLists.txt" 'git clone --depth 1 -b 10.0.0-stable https://github.com/godotengine/godot-cpp.git build/deps/godot-cpp-10'
    require_file "$deps/webrtc/addons/webrtc_native/webrtc_native.gdextension" 'unzip godot-extension-webrtc_native.zip -d build/deps/webrtc'
    require_file "$deps/godot-art/node_modules/@gltf-transform/core/package.json" 'npm install --prefix build/deps/godot-art --no-save --no-package-lock @gltf-transform/core@4.2.1 @gltf-transform/extensions@4.2.1 meshoptimizer@0.23.0 draco3dgltf@1.5.7'
    python3 -B scripts/prepare_assets.py --check --scene-assets || missing=1
fi
((missing == 0)) || exit 1

jobs=${JOBS:-8}
cmake --preset dev
cmake --build --preset dev --target nautilus_config_check nautilus_world_tool -j "$jobs"
options=(-DGAMEKIT_BUILD_PHYSICS=ON "-DCMAKE_PREFIX_PATH=$sdk;$jolt")
cmake -S . -B build/server "${options[@]}" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DNAUTILUS_BUILD_SERVER=ON
cmake --build build/server --target nautilus_server -j "$jobs"
if [[ ${1:-} != --server ]]; then
    cmake -S . -B build/godot-linux "${options[@]}" -DCMAKE_BUILD_TYPE=Release -DNAUTILUS_BUILD_SERVER=OFF \
        -DGAMEKIT_BUILD_GODOT=ON -DGAMEKIT_GODOT_CPP_DIR="$deps/godot-cpp-10"
    cmake --build build/godot-linux --target nautilus_godot_project -j "$jobs"
    project=build/godot-linux/godot/nautilus
    "${GODOT:-godot}" --headless --path "$project" --editor --import
    "${GODOT:-godot}" --headless --path "$project" --script res://tools/bake.gd -- "$PWD/build/godot-linux/lan-poses.txt"
fi
