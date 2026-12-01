#!/usr/bin/env bash
# 默认只监听本机；无需重新构建即可运行已生成网页。
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
[[ -f build/web/site/index.html && -f build/web/site/inventory.wasm && -f build/web/site/equipment.wasm && -f build/web/site/demo.html && -f build/web/site/combat.wasm && -f build/web/site/nautilus/nautilus.wasm ]] || { echo "请先运行 scripts/build.sh web"; exit 1; }
exec python3 -m http.server "${1:-8080}" --bind 127.0.0.1 --directory build/web/site
