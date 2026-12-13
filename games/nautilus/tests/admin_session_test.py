"""本地开发通道与真实 WebRTC 连接、SQLite 和离线工具的往返验收。"""
import os
from pathlib import Path
import sys
import tempfile

import lan_test

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/config-editor"))
from server import Editor, Session, WorldSaves, Conflict


def exercise(data, save, tool):
    worlds = WorldSaves(save, data, tool)
    os.environ.pop("NAUTILUS_DEV", None)
    with lan_test.server(data, save) as (port, _):
        try:
            Session(port).debug(dict(action="inspect"))
        except ValueError as exc:
            assert "开发脚本" in str(exc), exc
        else:
            raise AssertionError("普通宿主不应接受调试命令")
    os.environ["NAUTILUS_DEV"] = "1"
    with lan_test.server(data, save) as (port, codes):
        editor = Editor(ROOT, None, Session(port), worlds=worlds)
        run = editor.request
        assert run("catalog", {})["choices"]["actors"]
        assert run("debug", dict(action="inspect"))["players"] == []
        first, second = [lan_test.Client(port, code) for code in codes]
        try:
            frame = first.read()
            second.read()
            state = run("debug", dict(action="inspect"))
            assert len(state["players"]) == 2
            player = state["player"]

            def act(action, **args):
                return run("debug", dict(action=action, player=player, **args))

            act("gold", count=13)
            act("give", definition="nautilus_berry", count=2)
            assert act("inspect")["gold"] == state["gold"] + 13
            actor = act("spawn", definition="nautilus_rabbit")["entity"]
            act("remove", entity=actor)
            target = next(r["instance_id"] for r in frame["routes"] if r["scene_kind"] == 1)
            act("teleport", instance=target)
            first.read(lambda r: r["epoch"] == 2 and r["instance_id"] == target)
            act("teleport", planet=frame["planet_id"])
            first.read(lambda r: r["epoch"] == 3 and r["instance_id"] == frame["instance_id"])
            info = run("monitor", {})
            assert info["players"] == 2 and info["tx_bytes"] and info["events"], info
            snap = run("world", dict(action="snapshot"))
            assert len(snap["current"]["characters"]) == 2
            assert len(snap["snapshots"]) == 1
            try:
                run("world", dict(action="create", confirm=True, expected=snap["current"]["world_id"]))
            except Conflict:
                pass
            else:
                raise AssertionError("运行中不能覆盖世界")
            scenarios = run("scenario", {})["scenarios"]
            assert len(scenarios) == 7
            for preset in scenarios:
                result = run("scenario", dict(id=preset["id"], player=player))
                print(preset["id"], result["message"])
        finally:
            first.close()
            second.close()
    offline = Editor(ROOT, None, worlds=worlds)
    restored = offline.request("world", dict(action="restore", confirm=True,
                               expected=snap["current"]["world_id"], snapshot=snap["snapshots"][0]["id"]))
    assert len(restored["snapshots"]) == 2
    with lan_test.server(data, save) as (port, codes):
        client = lan_test.Client(port, codes[0])
        try:
            client.read()
            result = Session(port).debug(dict(action="inspect"))
            assert result["gold"] == state["gold"] + 13
            assert result["instance"] == frame["instance_id"]
        finally:
            client.close()


if __name__ == "__main__":
    lan_test.exe, data, lan_test.poses, tool = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory() as tmp:
        exercise(data, Path(tmp) / "world.sqlite3", tool)
    print("调试会话、双人联机、快照恢复通过")
