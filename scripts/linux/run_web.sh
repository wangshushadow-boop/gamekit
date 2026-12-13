#!/usr/bin/env bash
# 只启动本地已构建站点，不编译、不下载。
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
command -v python3 >/dev/null || { echo '缺少 Python 3，请手动执行：sudo apt install -y python3' >&2; exit 1; }
python3 scripts/check_web_site.py
exec python3 -m http.server "${1:-8080}" --bind 127.0.0.1 --directory build/web/site
