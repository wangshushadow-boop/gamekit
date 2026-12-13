#!/usr/bin/env bash
# 由局域网宿主启动 Jolt；宿主关闭管道时保存并退出。
set -euo pipefail
cd "$(dirname "$0")/../.."
build=build/server
save=${2:?缺少世界存档路径}
data=${3:?缺少游戏数据路径}
case $1 in
    linux) poses=build/godot-linux/lan-poses.txt ;;
    windows)
        poses=build/godot/lan-poses.txt
        save=$(wslpath -u "$save")
        data=$(wslpath -u "$data")
        ;;
    *) echo '未知的客户端平台' >&2; exit 2 ;;
esac
if [[ ! -f "$build/CMakeCache.txt" || ! -f "$poses" ]]; then
    echo '缺少服务端构建目录或动画轨迹，请先执行 scripts/windows/setup_dev.cmd 或 scripts/linux/setup_dev.sh。' >&2
    exit 1
fi
unset NAUTILUS_DEV
bind=${NAUTILUS_BIND_ADDRESS:-0.0.0.0}
if [[ ${4:-} == --dev ]]; then
    # 只有开发启动器显式请求调试。WSL 不隐式继承宿主的环境变量。
    export NAUTILUS_DEV=1
    bind=127.0.0.1
    echo "调试服务端 127.0.0.1:28777；日志 $build/dev.log" >&2
    exec 2>"$build/dev.log"
else
    cmake --build "$build" --target nautilus_server --parallel "${JOBS:-8}" >&2
fi
"$build/games/nautilus/nautilus_server" "$data" "$poses" "$bind" 28777 "$save" &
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
if ! kill -0 "$host_pid" 2>/dev/null; then
    trap - EXIT
    wait "$host_pid"
fi
