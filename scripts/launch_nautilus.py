"""启动本机开发会话。Godot 持有世界和存档锁，终端持有网页配置工具。"""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = os.name == "nt"
BUILD = ROOT / "build" / ("godot" if WINDOWS else "godot-linux")


def start_editor(save, data):
    # 令牌仅输出到终端，不能通过 Godot 的日志管道。
    command = ["bash", "scripts/linux/run_nautilus_config.sh", "--managed", save, data]
    if WINDOWS:
        command = ["wsl.exe", "--cd", str(ROOT), "--exec", *command, "windows"]
    return subprocess.Popen(command, stdin=subprocess.PIPE, cwd=ROOT)


def main(ready):
    log = BUILD / "dev.log"
    command = ([BUILD / "dist/Nautilus.exe"] if WINDOWS else
               [os.environ.get("GODOT", "godot"), "--path", BUILD / "godot/nautilus"])
    print(f"启动 Nautilus 本机调试世界，客户端日志 {log}", flush=True)
    print("开发与普通游玩使用同一存档。关闭游戏将停止服务端和网页工具。", flush=True)
    env = dict(os.environ, NAUTILUS_DEV="1", GAMEKIT_PROJECT_ROOT=str(ROOT),
               NAUTILUS_READY_FILE=str(ready))
    editor = None
    game = subprocess.Popen([*command, "--log-file", log, "--", "--dev"], cwd=ROOT, env=env)
    deadline = time.monotonic() + 90
    try:
        while game.poll() is None:
            if not editor and ready.is_file():
                save, data = json.loads(ready.read_text(encoding="utf-8"))
                print(f"游戏服已就绪。存档 {save}\n数据 {data}", flush=True)
                editor = start_editor(save, data)
            if editor and editor.poll() is not None:
                print("网页工具已退出，请检查 8765 端口和校验器，再单独运行 run_nautilus_config。", file=sys.stderr)
                break
            if not editor and time.monotonic() > deadline:
                print(f"世界启动超时。请检查 28777 端口、存档、build/server/dev.log 与 {log}", file=sys.stderr)
                break
            time.sleep(.2)
        result = game.wait()
        return result if editor and editor.poll() is None else 1
    finally:
        if editor:
            editor.stdin.close()
            editor.wait()


if __name__ == "__main__":
    try:
        with tempfile.TemporaryDirectory(dir=BUILD) as directory:
            sys.exit(main(Path(directory) / "ready.json"))
    except (OSError, ValueError) as error:
        sys.exit(f"启动失败，请检查构建目录与启动日志。{error}")
