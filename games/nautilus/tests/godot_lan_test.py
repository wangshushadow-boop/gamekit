"""在独立的临时存档与用户目录运行正式 Godot 客户端。"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

import lan_test


def journey(data, godot, project, script="journey", roles=("owner",), save=None, timeout=60):
    with tempfile.TemporaryDirectory() as tmp, lan_test.server(data, save) as (port, codes):
        clients = []
        try:
            for index, role in enumerate(roles):
                ready = Path(tmp) / f"{index}.ready"
                env = dict(os.environ, LAN_PORT=str(port), LAN_CHARACTER=role, LAN_READY=str(ready),
                           LAN_CODE=codes[min(index, 1)], XDG_DATA_HOME=str(Path(tmp) / role))
                clients.append(subprocess.Popen(
                    [godot, "--headless", "--path", project, "--script", f"res://tests/{script}.gd"],
                    env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
                # 第一名真实登录者获得出生星。等本次登录首帧，再启动下一位角色。
                if index + 1 < len(roles):
                    deadline = time.monotonic() + 15
                    while not ready.exists() and clients[-1].poll() is None and time.monotonic() < deadline:
                        time.sleep(.03)
                    if not ready.exists():
                        lan_test.check_client(clients[-1], "JOURNEY_OK")
                        raise AssertionError(f"{role} 未进入场景")
            failures = []
            for proc, role in zip(clients, roles):
                try:
                    lan_test.check_client(proc, f"JOURNEY_OK {role}", timeout)
                except AssertionError as error:
                    failures.append((role, error))
            if failures:
                raise AssertionError(script, failures)
        finally:
            for proc in clients:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
        print(script, *roles, "OK", flush=True)


if __name__ == "__main__":
    lan_test.exe, data, lan_test.poses, godot, project = sys.argv[1:6]
    with tempfile.TemporaryDirectory() as profile:
        os.environ["XDG_DATA_HOME"] = profile
        with lan_test.server(data) as args:
            lan_test.clients(*args, godot, project)
        print("多人会合 OK", flush=True)
        lan_test.asset_travel_clients(data, godot, project)
        print("重连与旅行 OK", flush=True)
        journey(data, godot, project)
        journey(data, godot, project, "spaces_journey")
        journey(data, godot, project, "inventory_journey")
        journey(data, godot, project, "combat_journey")
        journey(data, godot, project, "party_journey", ("owner", "guest"))
        journey(data, godot, project, "city_journey")
        journey(data, godot, project, "voyage_journey", ("owner", "guest"))
        journey(data, godot, project, "dungeon_journey", ("owner", "guest"))
        journey(data, godot, project, "boss_journey", ("owner", "guest"), timeout=125)
        journey(data, godot, project, "estate_journey", ("owner", "guest"))
        journey(data, godot, project, "site_journey")
        journey(data, godot, project, "industry_journey", timeout=125)
