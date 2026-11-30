#!/usr/bin/env bash
# Ubuntu / Debian：安装本地开发环境；--web 安装已验证的 Emscripten SDK。
set -euo pipefail
if [[ ${1:-} != "" && ${1:-} != "--web" ]]; then echo "用法: $0 [--web]"; exit 2; fi
sudo apt update
sudo apt install -y git build-essential cmake libyaml-cpp-dev python3 python3-yaml curl ca-certificates
if [[ ${1:-} == "--web" ]]; then
    sdk="${EMSDK_DIR:-$HOME/emsdk}"
    if [[ ! -d "$sdk" ]]; then git clone https://github.com/emscripten-core/emsdk.git "$sdk"; fi
    "$sdk/emsdk" install 4.0.15
    "$sdk/emsdk" activate 4.0.15
    echo "请执行 source \"$sdk/emsdk_env.sh\"；如未安装 Node.js/npm，请安装 Node.js 22 LTS。"
fi
