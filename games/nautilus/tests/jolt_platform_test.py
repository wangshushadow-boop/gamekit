"""Two loopback clients driving the optional Jolt scene through the real server."""
import json
import math
import socket
import subprocess
import sys
from contextlib import ExitStack


def delta(a, b):
    return [x - y for x, y in zip(a, b)]


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def run(server, data):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    with ExitStack() as stack:
        proc = stack.enter_context(subprocess.Popen(
            [server, "--jolt-platform", data, str(port)], stdout=subprocess.PIPE, text=True))
        stack.callback(proc.kill)
        clients, readers = [], []
        for role in ("OWNER", "GUEST"):
            ticket = proc.stdout.readline().split()
            assert len(ticket) == 2 and ticket[0] == role, ticket
            sock = stack.enter_context(socket.create_connection(("127.0.0.1", port), timeout=3))
            sock.sendall(f"JOIN1 {ticket[1]}\n".encode())
            clients.append(sock)
            readers.append(stack.enter_context(sock.makefile()))

        def frame():
            # 首次入场可能相差一个快照，按服务端固定步号对齐。
            a, b = [json.loads(stream.readline()) for stream in readers]
            while a["tick"] != b["tick"]:
                if a["tick"] < b["tick"]:
                    a = json.loads(readers[0].readline())
                else:
                    b = json.loads(readers[1].readline())
            assert a.pop("seat") == 1 and b.pop("seat") == 2
            assert a == b, "clients disagree on authoritative world state"
            return a

        s = frame()
        while s["tick"] < 30:
            s = frame()
        assert all(p["on_deck"] for p in s["players"]), s
        start_deck = s["deck"]
        start_box = dot(delta(s["box"], start_deck), s["forward"])
        baseline = math.dist(s["players"][1]["p"], [0, 0, 0])
        clients[0].sendall(b"MOVE 1 1 0\n")
        clients[1].sendall(b"MOVE 1 0 1\n")
        start_tick = s["tick"]
        touched = landed = airborne = False
        apex = 0.
        inherited = None
        radial_samples = []
        step_us = []
        while s["tick"] < start_tick + 100:
            prev = s
            s = frame()
            step_us.append(s["step_us"])
            pusher, jumper = s["players"]
            touched |= pusher["touching_box"]
            height = math.dist(jumper["p"], [0, 0, 0]) - baseline
            apex = max(apex, height)
            if not jumper["on_deck"] and height > .1:
                airborne = True
                if inherited is None:
                    inherited = dot(jumper["v"], s["forward"])
                prior = prev["players"][1]
                if not prior["on_deck"] and math.hypot(*prior["p"]) > baseline + .1:
                    dt = (s["tick"] - prev["tick"]) * .02
                    accel = [v / dt for v in delta(jumper["v"], prior["v"])]
                    inward = [-x / math.hypot(*prior["p"]) for x in prior["p"]]
                    g = dot(accel, inward)
                    assert g / math.hypot(*accel) > .99 and abs(g - s["gravity_mps2"]) < .5
                    radial_samples.append(g)
            if airborne and jumper["on_deck"]:
                landed = True
        box_travel = dot(delta(s["box"], s["deck"]), s["forward"]) - start_box
        assert touched and box_travel > 1., (touched, box_travel)
        assert landed and radial_samples and apex > .25 and abs(inherited - 2.) < .3, (landed, apex, inherited)
        assert math.dist(start_deck, s["deck"]) > 3.8
        assert all(p["ack"] == 1 and p["on_deck"] for p in s["players"])
        print(f"platform={math.dist(start_deck,s['deck']):.3f} m, box relative={box_travel:.3f} m, "
              f"jump height={apex:.3f} m, inherited={inherited:.3f} m/s, "
              f"radial acceleration={sum(radial_samples)/len(radial_samples):.3f} m/s^2, "
              f"landed={landed}, verified snapshots={len(step_us)}, "
              f"max sampled simulation step={max(step_us):.1f} us")


if __name__ == "__main__":
    run(*sys.argv[1:])
