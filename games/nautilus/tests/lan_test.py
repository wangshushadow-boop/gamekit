"""真实 WebRTC 会话、导出动画与可选的两个 Godot 进程。"""
import contextlib
import json
import re
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time


profiles = {}


@contextlib.contextmanager
def server(data, save=None):
    scratch = tempfile.TemporaryDirectory() if save is None else None
    if scratch:
        save = Path(scratch.name) / "world.sqlite3"
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    proc = subprocess.Popen([exe, data, poses, "127.0.0.1", str(port), str(save)],
                            stdout=subprocess.PIPE, text=True)
    try:
        codes = [proc.stdout.readline().split()[1] for _ in range(2)]
        profiles.update(zip(codes,(1,2)))
        yield port, codes
    finally:
        proc.terminate()
        try:
            status = proc.wait(timeout=5)
            if status:
                raise subprocess.CalledProcessError(status, proc.args)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            raise
        finally:
            if scratch:
                scratch.cleanup()


class Client:
    def __init__(self, port, code, profile=None):
        from rtc_test_peer import Peer
        self.peer=Peer(port,code,profiles.get(code,2) if profile is None else profile)
        self.scope=None
        self.asset_seq = 0
        self.asset_requests = {}
        self.asset_commands = set()
        self.world_asset_actions = set()

    def send(self, command, fast=False):
        for line in command.splitlines():
            kind,sequence,*args=line.split()
            if kind=="I" and len(args)==9 and int(args[-2]) in self.world_asset_actions:
                kind,args="J",[args[-2]]
            seq=int(sequence)
            serial=0
            if kind in self.asset_commands:
                if seq not in self.asset_requests:
                    self.asset_seq+=1
                    self.asset_requests[seq]=self.asset_seq
                serial=self.asset_requests[seq]
            self.peer.run(self.peer.submit(self.scope,kind,seq,args,serial,fast))

    def read(self, predicate=lambda x: True):
        end = time.monotonic() + 4
        while time.monotonic() < end:
            row = self.peer.frames.get(timeout=5)
            if row is None:raise ConnectionError("WebRTC session closed")
            if "motion" not in row:
                if "destinations" in row:
                    self.asset_commands = set(row["asset_commands"])
                    self.world_asset_actions = set(row["world_asset_actions"])
                self.scope = (row["universe_id"],row["instance_id"],row["epoch"])
                self.asset_seq = max(self.asset_seq, row.get("asset_seq", 0))
                if predicate(row):
                    return row
        raise AssertionError((row.get("seat"), row.get("tick"), row.get("result")))

    def close(self):
        self.peer.close()


def count(view, name):
    return sum(x[3] for x in view["items"] if x[1] == "nautilus_" + name)


def mixed_transport(port, codes):
    owner = Client(port, codes[0])
    try:
        first = owner.read()
        owner.send("A 1 0 0 0 0 0 0",fast=True)
        rejected=owner.read(lambda d:d["aim_rejected"]==1)
        assert rejected["aim_error"] and not rejected["aim_ack"]
        origin=next(x["world_origin"] for x in rejected["combat"] if x["id"]==rejected["self"])
        owner.send("A 2 "+" ".join(map(str,origin))+" 0 0 -1",fast=True)
        accepted=owner.read(lambda d:d["aim_ack"]==2)
        assert accepted["aim_rejected"]==1
        owner.send("I 10 0 0 0 0 0 0 0 0 0",fast=True)
        while owner.peer.samples.get(timeout=3)["motion"][1]!=10:pass
        owner.send("I 3 0 0 0 0 0 0 0 7 0")
        bought=owner.read(lambda d:d["gold"]<first["gold"])
        assert count(bought,"seed")==count(first,"seed")+1 and bought["ack"]==10
        owner.send("X 15")
        owner.read(lambda d:d["ack"]==15)
        owner.send("I 14 0 0 -1 0 0 -1 0 0 0",fast=True)
        assert owner.read()["ack"]==15
        owner.send("I 16 0 0 0 0 0 0 0 0 0")
        owner.read(lambda d:d["ack"]==16)
        # 发送只允许走可靠通道的命令，检查会话拒绝它。
        owner.send("X 17",fast=True)
        try:
            owner.read(lambda d:False)
        except ConnectionError:
            pass
        else:raise AssertionError("control command accepted on motion channel")
    finally:
        owner.close()


def live_tuning(port, codes):
    sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/config-editor"))
    from session import Session, Conflict
    admin = Session(port)
    owner, guest = Client(port, codes[0]), Client(port, codes[1])
    try:
        initial = owner.read()["live_rules"]
        assert guest.read()["live_rules"] == initial
        revision, sources = admin.snapshot()
        assert {k: v.encode().hex() for k, v in sources.items()} == initial
        assert len(initial) == 40
        def change(file, key, value):
            original = bytes.fromhex(initial[file]).decode()
            raw = re.sub(r"(?m)^( *" + key + r": *)[^ #\r\n]+", lambda m: m[1] + value, original)
            assert raw != original
            return raw

        changes = {}
        for file, key, value in [
            ("config/battle.yaml", "step_dodge_distance_m", "5.125"),
            ("config/behavior.yaml", "alert_range_m", "12.125"),
        ]:
            source = change(file, key, value)
            assert admin.submit(file, source, revision, validate=True) == revision
            revision = admin.submit(file, source, revision)
            changes[file] = source.encode().hex()
            accepted = owner.read(lambda d: file in d.get("live_rules", {}))
            assert accepted["live_rules"] == {file: changes[file]}
            assert guest.read(lambda d: "live_rules" in d)["live_rules"] == accepted["live_rules"]
        for expected, error in [(revision - 1, Conflict), (revision, ValueError)]:
            try:
                admin.submit("config/battle.yaml", change("config/battle.yaml", "step_dodge_distance_m", "-1"), expected)
            except error:
                assert admin.snapshot()[0] == revision
            else:
                raise AssertionError("非法或过期管理请求被接受")
        # 只修改服务端闪避策略，两名玩家使用新版本的完整角色状态，不再依赖旧准入预览表。
        previous_revision = owner.read()["rules_revision"]
        file = "config/battle.yaml"
        policy = bytes.fromhex(changes[file]).decode()
        before, evade = policy.split("\n    evade:", 1)
        evade,next_group = evade.split("\n    weapon_switch:",1)
        updated = before + "\n    evade:" + evade.replace("required_tags: [alive, stable]", "required_tags: [alive, airborne]", 1) + "\n    weapon_switch:" + next_group
        assert updated != policy
        changes[file] = updated.encode().hex()
        revision = admin.submit(file, updated, revision)
        accepted = owner.read(lambda d: file in d.get("live_rules", {}))
        updated_guest = guest.read(lambda d: file in d.get("live_rules", {}))
        assert accepted["rules_revision"] == updated_guest["rules_revision"] > previous_revision
        # 父模板只提交一个字段。已连接玩家及迟加入玩家都收到修改后的完整源文档。
        file = "config/definitions/actors/monsters.yaml"
        revision = admin.submit(file, change(file, "max_health", "19"), revision)
        accepted = owner.read(lambda d: file in d.get("live_rules", {}))
        changes[file] = accepted["live_rules"][file]
        assert "max_health: 19" in bytes.fromhex(changes[file]).decode()
        assert guest.read(lambda d: file in d.get("live_rules", {}))["live_rules"] == {file: changes[file]}
        # 两个引擎各消费自己的配置。客户端无需发起调参请求即可接收新版本。
        for file, old, new in [("threejs/camera.yaml", '"zoom_speed": 0.001', '"zoom_speed": 0.002'),
                               ("input_behavior.yaml", '"lock_range_m": 18.0', '"lock_range_m": 17.0')]:
            raw = sources[file].replace(old, new, 1)
            assert raw != sources[file]
            revision = admin.submit(file, raw, revision)
            changes[file] = raw.encode().hex()
            for peer in (owner, guest):
                assert peer.read(lambda d: file in d.get("live_rules", {}))["live_rules"] == {file: changes[file]}
        for peer in (owner, guest):
            peer.send("I 6 0 0 0 0 0 -1 0 21 0")
            frame = peer.read(lambda d: d["reliable_ack"] >= 6 and d["ack"] >= 6)
            actor = next(row for row in frame["combat"] if row["id"] == frame["self"])
            assert actor["dodge_phase"] < 0 and frame["actor_simulation"]
        late = Client(port, codes[1], 3)
        try:
            assert late.read()["live_rules"] == {**initial, **changes}
        finally:
            late.close()
    finally:
        guest.close()
        owner.close()


def projection(data):
    with tempfile.TemporaryDirectory() as tmp:
        fixture = Path(tmp) / "data"
        shutil.copytree(data, fixture)
        catalog = fixture / "config/definitions/buildings/buildings.yaml"
        catalog.write_text(catalog.read_text(encoding="utf-8").replace("id: 3 #", "id: 42 #"), encoding="utf-8")
        visuals = fixture / "config/presentation.yaml"
        visuals.write_text(visuals.read_text(encoding="utf-8").replace('"3": "warehouse"', '"42": "warehouse"'), encoding="utf-8")
        universe = fixture / "config/runtime.yaml"
        universe.write_text(universe.read_text().replace("on_disconnect: despawn", "on_disconnect: keep"))
        with server(fixture) as (port, codes):
            owner = Client(port, codes[0], 1)
            first = owner.read()
            assert any(row["kind"] == 42 for row in first["map"]["build_catalog"])
            guest = Client(port, codes[1], 2)
            ally = guest.read()["self"]
            owner.read(lambda d: ally in d["players"])
            guest.close()
            offline = owner.read(lambda d: ally not in d["players"] and any(x[0] == ally for x in d["actors"]))
            assert not next(x[10] for x in offline["actors"] if x[0] == ally)
            owner.send("C 1 42")
            owner.read(lambda d: count(d, "warehouse") > count(first, "warehouse"))
            owner.send("B 2 42 0")
            built = owner.read(lambda d: d["facilities"])["facilities"][0]
            assert built["kind"] == 42 and built["actions"]["scopes"] == [1]
            assert built["actions"]["remove"] and built["actions"]["upgrade"]
            building = built["id"]
            berry = next(x[0] for x in first["items"] if x[1] == "nautilus_berry")
            owner.send(f"F 3 {building} 1 {berry} 3")
            full = owner.read(lambda d: d["asset_reply_serial"] == 3)["facilities"][0]
            assert not full["actions"]["remove"] and not full["actions"]["upgrade"] and not full["actions"]["scopes"]
            item = full["items"][0][0]
            owner.send(f"F 4 {building} 2 {item} 1")
            partial = owner.read(lambda d: d["asset_reply_serial"] == 4)["facilities"][0]
            assert partial["items"][0][0] == item and partial["items"][0][3] == 2
            owner.close()


def shared(port, codes):
    owner, guest = [Client(port, code) for code in codes]
    a, b = [p.read(lambda d: len(d["players"]) == 2) for p in (owner, guest)]
    assert set(a["players"]) == set(b["players"]) == {a["self"], b["self"]}
    assert a["gold"] == b["gold"] and a["bag_names"] == b["bag_names"]
    assert sorted(x[1:] for x in a["items"]) == sorted(x[1:] for x in b["items"])
    assert not ({x[0] for x in a["items"]} & {x[0] for x in b["items"]})
    from websockets.exceptions import ConnectionClosed
    for code in (codes[0],"0"*32):
        denied=None
        try:
            denied=Client(port,code)
            denied.read()
        except (ConnectionError,ConnectionClosed):pass
        else:raise AssertionError("invalid or duplicate login accepted")
        finally:
            if denied:denied.close()
    for p in (owner, guest):
        p.send("I 1 0 0 0 0 0 0 0 10 0")
    harvested = [p.read(lambda d: d["resources"][0]) for p in (owner, guest)]
    assert sum(count(d, "wood") for d in harvested) == count(a, "wood") + count(b, "wood") + 1
    owner.send("B 2 1 0")
    building = owner.read(lambda d: d["buildings"])["buildings"][0][0]
    guest.send(f"S 3 {a['items'][0][0]}")
    guest.read(lambda d: d["result"] == 7)
    owner.send("I 3 0 0 0 0 0 0 0 7 0\nI 3 0 0 0 0 0 0 0 7 0")
    bought = owner.read(lambda d: d["gold"] < a["gold"])
    assert count(bought, "seed") == count(a, "seed") + 1 and bought["asset_result"] == 0
    owner.close()
    solo = guest.read(lambda d: len(d["players"]) == 1)
    assert solo["gold"] == b["gold"] and a["self"] not in [x[0] for x in solo["actors"]]
    owner = Client(port, codes[0])
    restored = owner.read()
    assert restored["gold"] == bought["gold"] and restored["items"] == bought["items"]
    owner.send(f"R 1 {building}")
    after_removal = owner.read(lambda d: not d["buildings"])
    # 访客移动、穿脱的必须是自己的实例，房主的格位和装备保持原样。
    worn = next(x for x in b["items"] if x[4] == 0)
    guest.send(f"U 4 0 0 -1")
    guest.read(lambda d: any(x[0] == worn[0] and x[4] < 0 for x in d["items"]))
    last_bag = len(b["bag_names"]) - 1
    guest.send(f"M 5 {worn[0]} {last_bag} {b['bag_slots'] - 1}")
    guest.read(lambda d: any(x[0] == worn[0] and x[6:8] == [last_bag, b["bag_slots"] - 1] for x in d["items"]))
    guest.send(f"E 6 {worn[0]} 0")
    equipped = guest.read(lambda d: any(x[0] == worn[0] and x[4] == 0 for x in d["items"]))
    me = next(x for x in equipped["actors"] if x[0] == equipped["self"])
    assert equipped["attributes"]["health"] == me[5] and equipped["attributes"]["max_health"] == me[6]
    guest.send(f"M 7 {after_removal['items'][0][0]} 0 0")
    rejected = guest.read(lambda d: d["result"] != 0)
    assert owner.read(lambda d: d["tick"] >= rejected["tick"])["items"] == after_removal["items"]
    # 不能在输入末尾追加执行者身份或命中结果。
    guest.send("I 8 0 0 0 0 0 0 0 3 0 1")
    owner.read(lambda d: len(d["players"]) == 1)
    owner.close()
    guest.close()


def many_players(port, codes):
    # 越过原有的双人席位、四角色和八连接上限，检查离开、补入和重连。
    clients = [Client(port, codes[0])]
    try:
        clients.extend(Client(port, codes[1], profile) for profile in range(2, 11))
        frames = [client.read(lambda d: len(d["players"]) == 10) for client in clients]
        ids = {d["self"] for d in frames}
        assert len(ids) == 10
        for frame in frames:
            assert set(frame["players"]) == ids
            assert ids <= {actor[0] for actor in frame["actors"]}
        lost = frames[4]["self"]
        clients.pop(4).close()
        clients[0].read(lambda d: len(d["players"]) == 9 and lost not in d["players"])
        replacement = Client(port, codes[1], 11)
        clients.append(replacement)
        assert replacement.read(lambda d: len(d["players"]) == 10)["self"] not in ids
        restored = Client(port, codes[1], 5)
        clients.append(restored)
        # 离场重连保留实体身份和随身资产。
        recovered=restored.read(lambda d: len(d["players"]) == 11)
        assert recovered["player_id"]==frames[4]["player_id"]
        assert recovered["self"]==lost
        assert recovered["self"] in recovered["players"] and len(set(recovered["players"]))==11
        assert recovered["gold"]==frames[4]["gold"] and recovered["items"]==frames[4]["items"]
    finally:
        for client in clients:
            client.close()


def distance_streams(port, codes):
    # 使用短半径测试场景，让访客从出生点走出订阅圈再折返。
    owner, guest = [Client(port, code) for code in codes]
    try:
        first = owner.read()
        guest_id = guest.read()["self"]
        if guest_id not in first["players"]:
            first = owner.read(lambda d: guest_id in d["entered"])
        assert any(x[0] == guest_id for x in first["actors"])
        while owner.peer.samples.get(timeout=3)["motion"][0]!=guest_id:pass
        guest.send("I 1 0 0 -1 0 0 -1 0 0 0")
        left = owner.read(lambda d: guest_id in d["left"])
        assert left["online_count"] == 2 and guest_id not in left["players"]
        assert guest_id not in {x[0] for x in left["actors"]}
        guest.send("X 2")
        while True:
            frame = owner.peer.samples.get(timeout=3)
            if frame["tick"] > left["tick"]:
                assert frame["motion"][0] == first["self"]
                if frame["tick"] >= left["tick"] + 14:
                    break
        guest.send("I 3 0 0 1 0 0 1 0 0 0")
        again = owner.read(lambda d: guest_id in d["entered"])
        assert guest_id in again["players"] and any(x[0] == guest_id for x in again["actors"])
        assert any(x["id"] == guest_id for x in again["combat"])
    finally:
        owner.close()
        guest.close()


def travel_roundtrip(data, save):
    # 以客户端真正收到的身份、背包实例、装备槽和回执为准。
    def assets(frame):
        return (frame["player_id"], frame["self"], frame["gold"], frame["bag_names"],
                frame["bag_slots"], sorted(frame["items"]), frame["slots"], frame["asset_seq"])

    with server(data, save) as (port, codes):
        a, b = [Client(port, code) for code in codes]
        try:
            first = a.read()
            second = b.read()
            universe, home = first["universe_id"], first["planet_id"]
            space = next(r["instance_id"] for r in first["routes"] if r["scene_kind"] == 1)
            assert a.scope == b.scope and first["self"] != second["self"]
            old = a.scope
            helmet = next(item[0] for item in first["items"] if item[1] == "nautilus_helmet")
            a.send(f"E 1 {helmet} 2")
            worn = a.read(lambda f: f["asset_reply_command"] == 1)
            assert worn["asset_reply_result"] == 0 and any(i[0] == helmet and i[4] == 2 for i in worn["items"])
            a.send(f"M 2 {helmet} 999 0")
            denied = a.read(lambda f: f["asset_reply_command"] == 2)
            assert denied["asset_reply_result"] != 0 and denied["items"] == worn["items"]
            a.send("I 3 0 0 0 0 0 0 0 22 0")
            action = a.read(lambda f: any(row[1:4] == [first["self"], 22, 0] for row in f["action_results"]))
            expected = assets(action), assets(second)
            a.send(f"V 4 {universe} 0 {space}")
            away = a.read(lambda f: f["epoch"] == 2)
            assert away["instance_id"] == space and away["self"] == first["self"]
            assert away["live_rules"] == first["live_rules"]
            b.read(lambda f: f["online_count"] == 1)
            b.send("I 1 1 0 0 0 0 0 0 0 0")
            b.read(lambda f: f["ack"] == 1)
            b.send("X 2")
            assert assets(b.read(lambda f: f["ack"] == 2)) == expected[1]
            a.peer.run(a.peer.submit(old, "E", 5, [helmet, 2], 1, False))
            replay = a.read(lambda f: f["asset_reply_command"] == 5)
            assert replay["asset_reply_result"] == 0 and replay["asset_seq"] == 2
            a.close()
            a = Client(port, codes[0])
            rejoined = a.read()
            assert rejoined["instance_id"] == space and rejoined["live_rules"] == first["live_rules"]
            a.send(f"V 1 {universe} {home} 0")
            back = a.read(lambda f: f["epoch"] == 2 and f["online_count"] == 2)
            assert assets(back) == expected[0]
            a.peer.run(a.peer.submit(old, "I", 6, [0, 0, 0, 0, 0, 0, 0, 22, 0], 0, False))
            a.send("X 7")
            # X 本身会产生取消回执，沿途每一帧都不应出现旧地址的攻击。
            def stopped_without_attack(frame):
                assert all(row[2] != 22 for row in frame["action_results"])
                return frame["ack"] == 7

            stopped = a.read(stopped_without_attack)
            assert assets(stopped) == expected[0]
        finally:
            a.close()
            b.close()
    with server(data, save) as (port, codes):
        for code, saved in zip(codes, expected):
            client = Client(port, code)
            try:
                frame = client.read()
                assert frame["instance_id"] == old[1] and assets(frame) == saved
            finally:
                client.close()


def instance_travel(data, save, short_range=False):
    # 只使用登录帧下发的入口，覆盖公共分线、离场、断线恢复以及非地表位姿持久化。
    with server(data, save) as (port, codes):
        first, second = [Client(port, code) for code in codes]
        base = first.read()
        second.read()
        routes = base["routes"]
        universe = base["universe_id"]
        home = base["planet_id"]
        lines = [entry for entry in routes if entry["scene_kind"] == 0]
        assert len(lines) == 2 and lines[0]["scene_id"] == lines[1]["scene_id"]
        public = lines[0]["planet_id"]
        first.send(f"V 1 {universe} {public} 0")
        a = first.read(lambda x: x["epoch"] == 2)
        second.send(f"V 1 {universe} {public} 0")
        b = second.read(lambda x: x["epoch"] == 2)
        assert a["instance_id"] != b["instance_id"] and a["scene_id"] == b["scene_id"]
        assert a["online_count"] == b["online_count"] == 1
        second.send(f"V 2 {universe} 0 {a['instance_id']}")
        second.read(lambda x: x["epoch"] == 3 and x["online_count"] == 2)
        first.read(lambda x: x["online_count"] == 2)
        first.send(f"V 2 {universe} 0 {base['instance_id']}")
        refused = first.read(lambda x: x["reliable_ack"] == 2)
        assert refused["epoch"] == 2 and refused["result"] != 0
        for seq, kind in enumerate((1, 2, 3), 3):
            target = next(entry["instance_id"] for entry in routes if entry["scene_kind"] == kind)
            first.send(f"V {seq} {universe} 0 {target}")
            frame = first.read(lambda x: x["epoch"] == seq)
            assert frame["scene_kind"] == kind and frame["instance_id"] == target
            assert len(frame["residents"]) == 1 and frame["residents"][0][0] == frame["self"]
        second.send(f"V 3 {universe} 0 {target}")
        second.read(lambda x: x["epoch"] == 4 and len(x["residents"]) == 2)
        own = first.read(lambda x: x["online_count"] == 2)["self"]
        first.send("I 6 1 0 0 0 0 -1 0 0 0")
        first.read(lambda x: x["ack"] == 6)
        second.read(lambda x: any(r[0] == own and r[1][0] > 0 for r in x["residents"]))
        if short_range:
            # 副本内跨格移动。超过 4 米离场，回到 2 米内重新出现，在线数与实体编号不变。
            hidden = second.read(lambda x: own not in x["players"])
            assert hidden["online_count"] == 2 and all(r[0] != own for r in hidden["residents"])
            first.send("I 7 -1 0 0 0 0 -1 0 0 0")
            visible = second.read(lambda x: own in x["players"])
            assert visible["online_count"] == 2
            assert any(r[0] == own and abs(r[1][0]) <= 2 for r in visible["residents"])
        first.send("X 8")
        stopped = first.read(lambda x: x["ack"] == 8)
        position = next(r[1] for r in stopped["residents"] if r[0] == own)
        first.close()
        second.read(lambda x: x["online_count"] == 1)
        second.close()
    with server(data, save) as (port, codes):
        returning = Client(port, codes[0])
        frame = returning.read()
        assert frame["instance_id"] == target and frame["self"] == own
        assert frame["residents"][0][1] == position
        returning.send(f"V 1 {universe} {home} 0")
        assert returning.read(lambda x: x["epoch"] == 2)["scene_kind"] == 0
        returning.close()


def asset_travel(data, save):
    # 可靠通道上旅行先到，资产请求仍使用旧地址。过期拒绝不能消耗流水或修改新实例。
    with server(data, save) as (port, codes):
        c = Client(port, codes[0])
        home = c.read()
        old = c.scope
        dungeon = next(r["instance_id"] for r in home["routes"] if r["scene_kind"] == 3)
        c.send(f"V 1 {old[0]} 0 {dungeon}")
        c.peer.run(c.peer.submit(old, "J", 2, [7], 1, False))
        stale = c.read(lambda d: d["asset_reply_command"] == 2)
        assert stale["instance_id"] == dungeon and stale["asset_reply_serial"] == 1
        assert stale["asset_reply_result"] == 16 and stale["asset_seq"] == 0 and stale["reliable_ack"] == 1
        c.send(f"V 3 {old[0]} {home['planet_id']} 0")
        back = c.read(lambda d: d["epoch"] == 3)
        assert back["gold"] == home["gold"]
        c.peer.run(c.peer.submit(old, "J", 4, [7], 1, False))
        assert c.read(lambda d: d["asset_reply_command"] == 4)["asset_reply_result"] == 16
        c.send("J 5 7")
        bought = c.read(lambda d: d["asset_reply_command"] == 5)
        assert bought["asset_reply_serial"] == bought["asset_seq"] == 1 and bought["asset_reply_result"] == 0
        assert count(bought, "seed") == count(home, "seed") + 1
        c.send(f"V 6 {old[0]} 0 {dungeon}")
        c.read(lambda d: d["epoch"] == 4)
        c.close()
    with server(data, save) as (port, codes):
        c = Client(port, codes[0])
        first = c.read()
        assert first["instance_id"] == dungeon and "J" in first["asset_commands"]
        # 异地重放必须核对身份、原地址、参数和流水，匹配时仅返回持久化结果。
        for seq, action, expected in [(1, 7, 0), (2, 6, 16)]:
            c.peer.run(c.peer.submit(old, "J", seq, [action], 1, False))
            receipt = c.read(lambda d: d["asset_reply_command"] == seq)
            assert receipt["asset_reply_result"] == expected and receipt["asset_seq"] == 1
        c.send(f"V 3 {old[0]} {home['planet_id']} 0")
        again = c.read(lambda d: d["epoch"] == 2)
        assert again["gold"] == bought["gold"] and again["items"] == bought["items"]
        c.close()


def restart(data, save):
    with server(data, save) as (port, codes):
        owner, guest = [Client(port, code) for code in codes]
        before, visitor = [p.read(lambda d: len(d["players"]) == 2) for p in (owner, guest)]
        owner.send("B 1 1 0")
        built = owner.read(lambda d: d["buildings"])
        held = next(x for x in visitor["items"] if x[4] == 0)
        guest.send(f"K 1 0 {held[0]}")
        guest.read(lambda d: d["slots"][0] == held[0])
        guest.send("W 2 0 2")
        guest.read(lambda d: d["slots"][2] == held[0])
        owner.close()
        guest.close()
    with server(data, save) as (port, codes):
        owner, guest = [Client(port, code) for code in codes]
        host, visitor = [p.read(lambda d: len(d["players"]) == 2) for p in (owner, guest)]
        assert host["buildings"] == built["buildings"] and host["gold"] == before["gold"]
        restored = next(x for x in visitor["items"] if x[0] == visitor["slots"][2])
        assert restored[1] == held[1] and restored[4] == 0
        guest.send(f"K 1 1 {host['items'][0][0]}")
        assert guest.read(lambda d: d["result"] != 0)["slots"][1] == 0
        guest.send("U 2 0 0 -1")
        guest.read(lambda d: all(x[4] != 0 for x in d["items"]))
        guest.send("I 3 0 0 0 0 0 0 0 26 0")
        guest.read(lambda d: any(x[0] == d["slots"][2] and x[4] == 0 for x in d["items"]))
        owner.close()
        guest.close()


def battle(port, codes):
    owner, guest = [Client(port, code) for code in codes]
    start = guest.read(lambda d: len(d["players"]) == 2)
    enemy = next(x for x in start["actors"] if x[3] == 0 and x[0] not in start["players"])
    guest.send("I 1 0 0 0 0 0 0 0 3 0")
    owner.close()
    hit = guest.read(lambda d: len(d["players"]) == 1 and any(
        e[2] == d["self"] and e[3] == enemy[0] and e[7] > 0 for e in d["impacts"]))
    assert next(x[5] for x in hit["actors"] if x[0] == enemy[0]) < enemy[5]
    guest.close()


def guest_bow(port, codes):
    owner, guest = [Client(port, code) for code in codes]
    start = guest.read(lambda d: len(d["players"]) == 2)
    actor = next(a for a in start["actors"] if a[0] == start["self"])
    fighter = next(a for a in start["combat"] if a["id"] == start["self"])
    up, forward = actor[1:3]
    origin = [v + 1.3 * u for v, u in zip(fighter["world_origin"], up)]
    direction = [.8 * u + .6 * f for u, f in zip(up, forward)]
    ray = " ".join(f"{v:.8f}" for v in origin + direction)
    guest.send(f"A 1 {ray}\nI 2 0 0 0 0 0 0 16 22 0")
    guest.read(lambda d: any(a["id"] == d["self"] and a["charge"] >= .3 for a in d["combat"]))
    guest.send("I 3 0 0 0 0 0 0 16 23 0")
    shot = guest.read(lambda d: d["arrows"])["arrows"][0]
    assert sum(a * b for a, b in zip(shot[2], direction)) > .95
    owner.read(lambda d: any(a[0] == shot[0] for a in d["arrows"]))
    owner.close()
    guest.close()


def check_client(proc, marker, timeout=60):
    try:
        log = proc.communicate(timeout=timeout)[0]
    except subprocess.TimeoutExpired:
        proc.kill()
        raise AssertionError(proc.communicate()[0][-2000:])
    # 与弱网测试相同，受限 Linux 上仍可通过服务端候选完成环回通信。
    errors = [line for line in log.splitlines() if "ERROR" in line and not (
        line.startswith("ERROR: rtc::impl::IceTransport::") and line.endswith((
            "juice: getifaddrs failed, errno=1", "juice: Failed to gather local host candidates")))]
    assert proc.returncode == 0 and marker in log and not errors, (errors, log[:2000], log[2000:][-500:])
    return log


def asset_travel_clients(data, godot, project):
    with tempfile.TemporaryDirectory() as tmp:
        for phase in ("0", "1"):
            with server(data, Path(tmp) / "travel.sqlite3") as (port, codes):
                with subprocess.Popen(
                    [godot, "--headless", "--path", project, "--script", "res://tests/asset_travel_test.gd"],
                    env=dict(os.environ, XDG_DATA_HOME=tmp, LAN_PORT=str(port), LAN_CODE=codes[0], LAN_RETURN=phase),
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) as proc:
                    check_client(proc, "ASSET_TRAVEL_OK")


def clients(port, codes, godot, project):
    processes = []
    profiles_dir = tempfile.TemporaryDirectory()
    try:
        for index, code in enumerate(codes):
            processes.append(subprocess.Popen(
                [godot, "--headless", "--path", project, "--script", "res://tests/smoke.gd"],
                env=dict(os.environ, LAN_PORT=str(port), LAN_CODE=code, LAN_CHARACTER=f"smoke-{index}",
                         XDG_DATA_HOME=str(Path(profiles_dir.name) / str(index))),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
        owner, guest = [json.loads(check_client(proc, "LAN_OK ").split("LAN_OK ", 1)[1].splitlines()[0])
                        for proc in processes]
        assert (owner["seat"], guest["seat"]) == (1, 2) and owner["player"] != guest["player"]
        assert owner["universe"] == guest["universe"] and owner["instance"] == guest["instance"]
        assert owner["self"] != guest["self"] and (owner["peer"], guest["peer"]) == (guest["self"], owner["self"])
        # 两端分别汇总整段联机收到的物品实例，装备外观可以相同，私人物品不能串包。
        assert owner["items"] and guest["items"] and set(owner["items"]).isdisjoint(guest["items"])
    finally:
        for proc in processes:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
        profiles_dir.cleanup()


if __name__ == "__main__":
    exe, data, poses = sys.argv[1:4]
    if sys.argv[4:] == ["--roundtrip"]:
        with tempfile.TemporaryDirectory() as tmp:
            travel_roundtrip(data, Path(tmp) / "roundtrip.sqlite3")
        print("G1 WebRTC roundtrip OK")
        sys.exit(0)
    projection(data)
    if sys.argv[4:] == ["--projection"]:
        print("LAN projection OK")
        sys.exit(0)
    with server(data) as args:
        mixed_transport(*args)
    with server(data) as args:
        live_tuning(*args)
    with server(data) as args:
        shared(*args)
    with tempfile.TemporaryDirectory() as tmp:
        crowded = Path(tmp) / "crowded.sqlite3"
        with server(data, crowded) as args:
            many_players(*args)
        with server(data, crowded) as (port, codes):
            returning = Client(port, codes[1], 11)
            assert returning.read()["seat"] == 2
            returning.close()
        travel_roundtrip(data, Path(tmp) / "roundtrip.sqlite3")
        asset_travel(data, Path(tmp) / "transactions.sqlite3")
        instance_travel(data, Path(tmp) / "instances.sqlite3")
        restart(data, Path(tmp) / "shared.sqlite3")
        broken = Path(tmp) / "broken"
        broken.write_text("POSE1 1\n1 0 missing\n")
        assert subprocess.run([exe, data, broken], capture_output=True, timeout=5).returncode == 1
        fixture = Path(tmp) / "data"
        shutil.copytree(data, fixture)
        interest = fixture / "config/runtime.yaml"
        spawns = fixture / "config/definitions/spawns/spawns.yaml"
        profile = spawns.read_text().split("\n    actors:", 1)[0]
        spawns.write_text(profile + "\n    actors:\n      - {definition_id: nautilus_raider, x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword], spares: []}\n")
        with server(fixture) as args:
            battle(*args)
        config = fixture / "config/items.yaml"
        config.write_text(config.read_text().replace("starter_main_hand: nautilus_sword", "starter_main_hand: nautilus_bow"))
        with server(fixture) as args:
            guest_bow(*args)
        spawns.write_text(profile + "\n    actors: []\n")
        settings = interest.read_text()
        for key, value in (("near_m", ".5"), ("mid_m", "1"), ("enter_m", "2"), ("leave_m", "4")):
            settings = "\n".join("  " + key + ": " + value if line.startswith("  " + key + ":") else line for line in settings.split("\n"))
        interest.write_text(settings)
        instance_travel(fixture, Path(tmp) / "short_range.sqlite3", short_range=True)
        with server(fixture) as args:
            distance_streams(*args)
    if len(sys.argv) > 4:
        asset_travel_clients(data, *sys.argv[4:])
        with server(data) as args:
            clients(*args, *sys.argv[4:])
    print("LAN tests passed")
