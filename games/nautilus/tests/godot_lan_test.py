"""在独立的临时存档与用户目录运行正式 Godot 客户端。"""
import argparse
import os
from pathlib import Path
import subprocess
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


# 每个用例单独启动权威服和指定数量的正式客户端。长用例保留活动排期和生产工时。
JOURNEYS = {
    "journey": 1, "spaces": 1, "inventory": 1, "combat": 1, "party": 2,
    "city": 1, "voyage": 2, "dungeon": 2, "boss": 2,
    "estate": 2, "site": 1, "industry": 1,
    "market": 3, "research": 2, "care": 2, "guild": 2,
    "engineering": 1, "conflict": 2, "invasion": 2,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("server", "data", "poses", "godot", "project"):
        parser.add_argument(key)
    cases = ("peers", "travel", *JOURNEYS)
    parser.add_argument("--case", action="append", choices=cases, help="只运行指定用例，可重复指定")
    args = parser.parse_args()
    lan_test.exe, lan_test.poses = args.server, args.poses
    selected = args.case or cases
    with tempfile.TemporaryDirectory() as profile:
        os.environ["XDG_DATA_HOME"] = profile
        for case in selected:
            if case == "peers":
                with lan_test.server(args.data) as network:
                    lan_test.clients(*network, args.godot, args.project)
                print("多人会合 OK", flush=True)
            elif case == "travel":
                lan_test.asset_travel_clients(args.data, args.godot, args.project)
                print("重连与旅行 OK", flush=True)
            else:
                roles = ("owner", "guest", "carrier", "rival")[:JOURNEYS[case]]
                script = case if case == "journey" else case + "_journey"
                journey(args.data, args.godot, args.project, script, roles, timeout=125)
    print(f"Godot 联机验收通过 {len(selected)} 项", flush=True)


if __name__ == "__main__":
    main()
