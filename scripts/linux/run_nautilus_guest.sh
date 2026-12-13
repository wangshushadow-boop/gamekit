#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
if ! command -v "${GODOT:-godot}" >/dev/null || [[ ! -f build/godot-linux/godot/nautilus/project.godot ]]; then
    echo '请先设置 GODOT 并运行 bash scripts/linux/run_nautilus_dev.sh，以第一个角色登录。' >&2
    exit 1
fi
echo '请在副窗口输入另一个角色名，只加入本机调试世界。'
exec "${GODOT:-godot}" --path build/godot-linux/godot/nautilus -- --client --dev-guest
