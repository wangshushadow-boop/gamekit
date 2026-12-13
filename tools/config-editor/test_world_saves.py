import json
from contextlib import closing
import os
from pathlib import Path
import sqlite3
import sys
import tempfile
import unittest

from session import Conflict
from world_saves import WorldSaves


ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "games/nautilus"
TOOL = Path(os.environ.get("NAUTILUS_WORLD_TOOL", ROOT / "build/native/games/nautilus/nautilus_world_tool"))


@unittest.skipUnless(sys.platform == "linux", "世界管理依赖 Linux 宿主文件锁")
class WorldSavesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.save = Path(tmp.name) / "test #1.sqlite3"
        self.world = WorldSaves(self.save, DATA, TOOL)

    def request(self, action="list", **params):
        return self.world.request(dict(action=action, **params))

    def test_confirmation_and_paths(self):
        self.assertIsNone(self.request()["current"])
        for seed in (True, -1, 1.5, "1e5", str(2**64), "١"):
            with self.subTest(seed=seed), self.assertRaises(ValueError):
                self.request("create", seed=seed, confirm=True, expected="")
        with self.assertRaises(ValueError):
            self.request("create", expected="", confirm=1)
        with self.assertRaises(Conflict):
            self.request("create", expected="stale", confirm=True)
        with self.assertRaises(ValueError):
            self.request("restore", snapshot="../other", expected="", confirm=True)
        with self.assertRaises(ValueError):
            self.request("snapshot", path="other")
        self.assertFalse(self.save.exists())

    def test_existing_incompatible_save_is_preserved(self):
        with closing(sqlite3.connect(self.save)) as db:
            db.execute("PRAGMA user_version=2")
        baseline = self.save.read_bytes()
        with self.assertRaises(ValueError):
            self.request("create", expected="", confirm=True)
        self.assertEqual(self.save.read_bytes(), baseline)

    def test_orphan_log_and_snapshot_link(self):
        log = Path(str(self.save) + "-wal")
        log.write_bytes(b"pending")
        with self.assertRaises(Conflict):
            self.request("create", expected="", confirm=True)
        self.assertFalse(self.save.exists())
        self.assertEqual(log.read_bytes(), b"pending")
        self.world.snapshots.symlink_to(self.save.parent, target_is_directory=True)
        with self.assertRaises(ValueError):
            self.request("snapshot")

    def test_host_lock_and_online_wal(self):
        import fcntl
        with Path(str(self.save) + ".lock").open("wb") as lock, closing(sqlite3.connect(self.save)) as db:
            fcntl.flock(lock, fcntl.LOCK_EX)
            db.executescript("""
                PRAGMA journal_mode=WAL;
                PRAGMA user_version=3;
                CREATE TABLE metadata(key TEXT PRIMARY KEY,body TEXT);
                CREATE TABLE records(kind TEXT,id INTEGER);
                INSERT INTO metadata VALUES ('schema_version','23'),('tick','7'),
                    ('world_id','0123456789abcdef0123456789abcdef'),
                    ('universes','[{universe_id: 1, seed: 0}]'),('players','secret');
                INSERT INTO records VALUES ('characters',5),('characters',11);
            """)
            db.execute("UPDATE metadata SET body='8' WHERE key='tick'")
            self.assertGreater(Path(str(self.save) + "-wal").stat().st_size, 0)
            state = self.request("snapshot")
            self.assertNotIn("secret", json.dumps(state))
            snapshot = state["snapshots"][0]
            self.assertEqual(snapshot["tick"], 7)
            self.assertEqual(snapshot["characters"], [5, 11])
            with self.assertRaises(Conflict):
                self.request("restore", snapshot=snapshot["id"], expected=snapshot["world_id"], confirm=True)
            db.commit()
        self.assertEqual(self.request()["current"]["tick"], 8)
        self.assertEqual(self.request()["snapshots"][0]["tick"], 7)

    @unittest.skipUnless(TOOL.is_file(), "需构建 nautilus_world_tool")
    def test_native_create_reset_restore(self):
        original = (DATA / "config/world.yaml").read_bytes()
        seed = str(2**64 - 1)
        first = self.request("create", expected="", confirm=True, seed=seed)["current"]
        self.assertEqual(first["seed"], seed)
        self.assertEqual((DATA / "config/world.yaml").read_bytes(), original)
        reset = self.request("create", expected=first["world_id"], confirm=True)
        second = reset["current"]
        self.assertNotEqual(first["world_id"], second["world_id"])
        self.assertEqual(second["seed"], reset["default_seed"])
        snapshot = reset["snapshots"][0]["id"]
        restored = self.request("restore", expected=second["world_id"], confirm=True, snapshot=snapshot)
        self.assertEqual(restored["current"], first)
        self.assertEqual(len(restored["snapshots"]), 2)
        with self.assertRaises(Conflict):
            self.request("create", expected=second["world_id"], confirm=True)
        # 有效 SQLite 但缺少游戏关系记录，必须由 WorldStore 拒绝，原世界仍然可用。
        path = self.world.snapshots / (snapshot + ".sqlite3")
        with closing(sqlite3.connect(path)) as db:
            db.execute("DELETE FROM metadata WHERE key='relationships'")
            db.commit()
        with self.assertRaises(ValueError):
            self.request("restore", expected=first["world_id"], confirm=True, snapshot=snapshot)
        self.assertEqual(self.request()["current"], first)


if __name__ == "__main__":
    unittest.main()
