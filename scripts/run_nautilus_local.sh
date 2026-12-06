#!/usr/bin/env bash
# 由局域网宿主启动 Jolt；宿主关闭管道时保存并退出。
set -euo pipefail
cd "$(dirname "$0")/.."
build=build/jolt-server
client=build/godot-win
data="$client/dist/data"
poses="$client/lan-poses.txt"
if [[ ${1:-} == linux ]]; then
    data=build/godot-linux/godot/nautilus/data
    poses=build/godot-linux/poses.txt
fi
if [[ ! -f "$build/CMakeCache.txt" || ! -f "$poses" ]]; then
    echo '缺少 Jolt 构建目录或动画轨迹，请先按项目说明构建。' >&2
    exit 1
fi
save=${2:?缺少世界存档路径}
data=${3:-$data}
rules=${4:-}
if [[ ${1:-} == windows ]]; then
    save=$(wslpath -u "$save")
    data=$(wslpath -u "$data")
    if [[ -n "$rules" ]]; then rules=$(wslpath -u "$rules"); fi
fi
export NAUTILUS_ACTIVE_RULES="$rules"
cmake --build "$build" --target nautilus_server --parallel 8 >&2
"$build/games/nautilus/nautilus_server" "$data" "$poses" 127.0.0.1 28777 "$save" &
host_pid=$!
cleanup() {
    kill "$host_pid" 2>/dev/null || true
    wait "$host_pid" 2>/dev/null || true
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' HUP TERM
# 服务端的 OWNER / GUEST 两行直接写入父进程管道。
while kill -0 "$host_pid" 2>/dev/null; do
    if read -r -t 1 command; then break; else rc=$?; fi
    if (( rc <= 128 )); then break; fi
done
