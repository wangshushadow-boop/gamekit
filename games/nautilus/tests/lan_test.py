"""真实 TCP 会话、导出动画与可选的两个 Godot 进程。运行方法见 docs/lan.md。"""
import contextlib
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time


@contextlib.contextmanager
def server(data):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    proc = subprocess.Popen([exe, data, poses, "127.0.0.1", str(port)],
                            stdout=subprocess.PIPE, text=True)
    try:
        codes = [proc.stdout.readline().split()[1] for _ in range(2)]
        yield port, codes
    finally:
        proc.terminate()
        proc.wait(timeout=5)


class Client:
    def __init__(self, port, code):
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=4)
        self.stream = self.sock.makefile("rb")
        self.send("JOIN1 " + code)

    def send(self, command):
        self.sock.sendall((command + "\n").encode())

    def read(self, predicate=lambda x: True):
        end = time.monotonic() + 4
        while time.monotonic() < end:
            row = json.loads(self.stream.readline())
            if predicate(row):
                return row
        raise AssertionError((row["seat"], row["tick"], row["result"]))

    def close(self):
        self.stream.close()
        self.sock.close()


def count(view, name):
    return sum(x[3] for x in view["items"] if x[1] == "nautilus_" + name)


def shared(port, codes):
    owner, guest = [Client(port, code) for code in codes]
    a, b = [p.read(lambda d: d["teammate"]) for p in (owner, guest)]
    assert a["self"] == b["teammate"] and b["self"] == a["teammate"]
    assert not ({x[0] for x in a["items"]} & {x[0] for x in b["items"]})
    for code in (codes[0], "0" * 32):
        denied = Client(port, code)
        assert not denied.stream.readline()
        denied.close()
    for p in (owner, guest):
        p.send("I 1 0 0 0 10 0")
    harvested = [p.read(lambda d: d["resources"][0]) for p in (owner, guest)]
    assert sum(count(d, "wood") for d in harvested) == count(a, "wood") + count(b, "wood") + 1
    owner.send("B 2 1")
    building = owner.read(lambda d: d["buildings"])["buildings"][0][0]
    guest.send(f"R 2 {building}")
    assert guest.read(lambda d: d["result"] == 31)["buildings"][0][0] == building
    guest.send(f"S 3 {a['items'][0][0]}")
    guest.read(lambda d: d["result"] == 7)
    owner.send("I 3 0 0 0 7 0\nI 3 0 0 0 7 0")
    bought = owner.read(lambda d: d["gold"] < a["gold"])
    assert count(bought, "seed") == count(a, "seed") + 1 and bought["result"] == 7
    owner.close()
    solo = guest.read(lambda d: not d["teammate"])
    assert solo["gold"] == b["gold"] and a["self"] not in [x[0] for x in solo["actors"]]
    owner = Client(port, codes[0])
    restored = owner.read()
    assert restored["gold"] == bought["gold"] and restored["items"] == bought["items"]
    owner.send(f"R 1 {building}")
    owner.read(lambda d: not d["buildings"])
    # 不能在输入末尾追加执行者身份或命中结果。
    guest.send("I 4 0 0 0 3 0 1")
    owner.read(lambda d: not d["teammate"])
    owner.close()
    guest.close()


def battle(port, codes):
    owner, guest = [Client(port, code) for code in codes]
    start = guest.read(lambda d: d["teammate"])
    enemy = next(x for x in start["actors"] if x[3] == 0 and x[0] not in (start["self"], start["teammate"]))
    guest.send("I 1 0 0 0 3 0")
    owner.close()
    hit = guest.read(lambda d: not d["teammate"] and any(
        e[2] == d["self"] and e[3] == enemy[0] and e[7] > 0 for e in d["impacts"]))
    assert next(x[5] for x in hit["actors"] if x[0] == enemy[0]) < enemy[5]
    guest.close()


def clients(port, codes, godot, project):
    processes = []
    try:
        for code in codes:
            processes.append(subprocess.Popen(
                [godot, "--headless", "--path", project, "--script", "res://lan/smoke.gd"],
                env=dict(os.environ, LAN_PORT=str(port), LAN_CODE=code),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
        for proc in processes:
            log = proc.communicate(timeout=60)[0]
            assert proc.returncode == 0 and "LAN_OK" in log and "ERROR" not in log, log[:2000]
    finally:
        for proc in processes:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


if __name__ == "__main__":
    exe, data, poses = sys.argv[1:4]
    with server(data) as args:
        shared(*args)
    with tempfile.TemporaryDirectory() as tmp:
        broken = Path(tmp) / "broken"
        broken.write_text("POSE1 1\n1 0 missing\n")
        assert subprocess.run([exe, data, broken], capture_output=True, timeout=5).returncode == 1
        fixture = Path(tmp) / "data"
        shutil.copytree(data, fixture)
        (fixture / "templates/combat/actors.yaml").write_text(
            "schema_version: 1\nactors:\n  - {x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword], spares: []}\n")
        with server(fixture) as args:
            battle(*args)
    if len(sys.argv) > 4:
        with server(data) as args:
            clients(*args, *sys.argv[4:])
    print("LAN tests passed")
