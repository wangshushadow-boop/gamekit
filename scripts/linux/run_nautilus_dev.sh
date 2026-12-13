#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
bash scripts/linux/setup_dev.sh
exec python3 -B scripts/launch_nautilus.py
