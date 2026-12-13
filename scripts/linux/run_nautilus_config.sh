#!/usr/bin/env bash
# 单独运行可离线管理本机存档。开发启动器传入 Godot 实际使用的路径。
set -euo pipefail
cd "$(dirname "$0")/../.."
mode=${1:---dev}
save=${2:-"${XDG_DATA_HOME:-$HOME/.local/share}/godot/app_userdata/Nautilus - Godot/nautilus-online.sqlite3"}
data=${3:-"$PWD/build/godot-linux/godot/nautilus/data"}
if [[ ${4:-} == windows ]]; then
    save=$(wslpath -u "$save")
    data=$(wslpath -u "$data")
fi
editor=(python3 -B tools/config-editor/server.py --local --write-project --open-browser --dev --save "$save" --data "$data")
echo "网页工具仅在本机可用。浏览器未自动打开时请复制下方完整链接，勿分享令牌。"
if [[ $mode == --dev ]]; then
    exec "${editor[@]}"
fi
[[ $mode == --managed ]] || { echo "用法: $0 [--dev]" >&2; exit 2; }
# 游戏票据先于管理套接字创建，确认本机快照能读出后再打开页面。
python3 -B - <<'PY'
import sys, time
sys.path.insert(0, "tools/config-editor")
from session import Session
for _ in range(50):
    try:
        Session(28777).snapshot()
        break
    except ConnectionRefusedError:
        time.sleep(.1)
else:
    sys.exit("本机管理通道未就绪，请检查服务端日志。")
PY
"${editor[@]}" &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true' EXIT
# Windows 关闭 wsl.exe 不一定会结束其子进程，改用启动器的管道 EOF。
while kill -0 "$pid" 2>/dev/null; do
    if read -r -t 1; then break; else rc=$?; fi
    if (( rc <= 128 )); then break; fi
done
