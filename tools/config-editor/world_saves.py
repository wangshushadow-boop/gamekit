"""本机开发工具只能管理命令行指定的世界与该世界的快照。"""
from contextlib import closing, contextmanager
import os
from pathlib import Path
import re
import secrets
import shutil
import sqlite3
import subprocess
import tempfile
import time

import yaml

from session import Conflict


SNAPSHOT_ID = re.compile(r"[0-9]{8}T[0-9]{6}Z-[a-f0-9]{12}")
JOURNALS = ("-wal", "-shm", "-journal")


def seed_text(value):
    # JSON 数值可能被浏览器截断，输入输出使用十进制字符串。
    if not re.fullmatch(r"[0-9]{1,20}", str(value)) or int(value) >= 2**64:
        raise ValueError("种子须为 0 到 18446744073709551615 之间的整数")
    return str(int(value))


def check_path(path):
    if path.is_symlink() or (path.exists() and not path.is_file()):
        raise ValueError("存档与快照必须是普通文件")


@contextmanager
def open_db(path, mode="ro"):
    for suffix in ("", *JOURNALS):
        check_path(Path(str(path) + suffix))
    with closing(sqlite3.connect(path.as_uri() + "?mode=" + mode, uri=True)) as db:
        db.execute("PRAGMA trusted_schema=OFF")
        yield db


def summary(path):
    with open_db(path) as db:
        db.execute("BEGIN")
        if db.execute("PRAGMA user_version").fetchone() != (3,):
            raise ValueError("世界数据库版本不兼容，须为版本 3")
        # 仅投影界面所需的元数据与角色编号，不查询玩家登录信息。
        meta = dict(db.execute("SELECT key,body FROM metadata "
                               "WHERE key IN ('schema_version','world_id','tick','universes')"))
        if meta.get("schema_version") != "23":
            raise ValueError("世界存档版本不兼容，须为版本 23")
        world_id = meta.get("world_id", "")
        if not re.fullmatch("[a-f0-9]{32}", world_id):
            raise ValueError("世界编号无效")
        seed = yaml.safe_load(meta["universes"])[0]["seed"]
        rows = db.execute("SELECT id FROM records WHERE kind='characters' ORDER BY id")
        return dict(world_id=world_id, tick=int(meta["tick"]), seed=seed_text(seed),
                    characters=[row[0] for row in rows])


def backup(source, target, *, replace=False):
    # sqlite3_backup 会合并已提交的 WAL，目标写入失败时 SQLite 回滚整个事务。
    deadline = time.monotonic() + 20

    def progress(status, remaining, total):
        if status != sqlite3.SQLITE_DONE and time.monotonic() >= deadline:
            raise Conflict("世界数据库繁忙，请稍后重试")

    if not replace:
        target.touch(mode=0o600, exist_ok=False)
    with open_db(source) as src, open_db(target, "rw") as dst:
        src.backup(dst, pages=256, progress=progress)
        if not replace:
            dst.execute("PRAGMA journal_mode=DELETE")
            if dst.execute("PRAGMA quick_check").fetchall() != [("ok",)]:
                raise ValueError("快照完整性校验失败")


class WorldSaves:
    def __init__(self, save: Path, data: Path, tool: Path):
        self.save = save.absolute()
        self.snapshots = self.save.with_name(self.save.name + ".snapshots")
        self.data = data
        self.tool = tool

    def request(self, data):
        try:
            return self._request(data)
        except (sqlite3.Error, yaml.YAMLError, IndexError, KeyError, TypeError) as error:
            raise ValueError("世界数据库或配置无效，请检查存档与启动数据目录") from error

    def _request(self, data):
        action = data.get("action")
        allowed = {"list": set(), "snapshot": set(), "create": {"seed", "confirm", "expected"},
                   "restore": {"snapshot", "confirm", "expected"}}
        if action not in allowed or data.keys() - allowed[action] - {"action"}:
            raise ValueError("世界操作或参数无效")
        if self.snapshots.is_symlink():
            raise ValueError("快照目录不允许使用符号链接")
        check_path(self.save)
        config = yaml.safe_load((self.data / "config/world.yaml").read_text(encoding="utf-8"))
        default = seed_text(config["universe"]["seed"])
        if action != "list":
            self.save.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=self.save.parent) as tmp:
                if action == "snapshot":
                    self._snapshot(Path(tmp))
                else:
                    self._switch(data, config, Path(tmp))
        snapshots = []
        for path in sorted(self.snapshots.glob("*.sqlite3"), reverse=True):
            if SNAPSHOT_ID.fullmatch(path.stem) and not path.is_symlink():
                try:
                    snapshots.append(dict(id=path.stem, **summary(path)))
                except (ValueError, sqlite3.Error, yaml.YAMLError, IndexError, KeyError, TypeError):
                    # 不兼容的旧快照保留原文件，不阻塞其他快照。
                    continue
        return dict(current=summary(self.save) if self.save.exists() else None,
                    snapshots=snapshots, default_seed=default)

    def _snapshot(self, tmp):
        if not self.save.exists():
            raise ValueError("尚无可保存的世界")
        candidate = tmp / "snapshot.sqlite3"
        backup(self.save, candidate)
        summary(candidate)
        self.snapshots.mkdir(mode=0o700, exist_ok=True)
        name = time.strftime("%Y%m%dT%H%M%SZ-", time.gmtime()) + secrets.token_hex(6)
        # 同文件系统内发布完整快照，重名时拒绝覆盖。
        os.link(candidate, self.snapshots / (name + ".sqlite3"))

    def _switch(self, data, config, tmp):
        import fcntl
        if data.get("confirm") is not True:
            raise ValueError("新建和恢复世界需要明确确认")
        # 与 WorldStore 使用相同的排他锁，覆盖检查、自动快照与切换。
        lock = self.save.with_name(self.save.name + ".lock")
        check_path(lock)
        with lock.open("ab") as handle:
            try:
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError as error:
                raise Conflict("世界正在运行，请先停服") from error
            current = summary(self.save) if self.save.exists() else None
            if data.get("expected") != (current["world_id"] if current else ""):
                raise Conflict("当前世界已变化，请刷新后重新确认")
            if not current and any(os.path.lexists(str(self.save) + suffix) for suffix in JOURNALS):
                raise Conflict("发现遗留的数据库日志，请先检查原存档")
            candidate = tmp / "candidate.sqlite3"
            if data["action"] == "restore":
                name = data.get("snapshot", "")
                if not isinstance(name, str) or not SNAPSHOT_ID.fullmatch(name):
                    raise ValueError("快照编号无效")
                backup(self.snapshots / (name + ".sqlite3"), candidate)
                summary(candidate)
                self._run("validate", self.data, candidate)
            else:
                root = self.data
                if "seed" in data:
                    config["universe"]["seed"] = int(seed_text(data["seed"]))
                    root = tmp
                    shutil.copytree(self.data / "config", tmp / "config")
                    (tmp / "config/world.yaml").write_text(yaml.safe_dump(config), encoding="utf-8")
                self._run("create", root, candidate)
                if root != self.data:
                    self._run("validate", self.data, candidate)
                summary(candidate)
            if current:
                self._snapshot(tmp)
                backup(candidate, self.save, replace=True)
            else:
                os.link(candidate, self.save)

    def _run(self, action, root, candidate):
        if not self.tool.is_file():
            raise ValueError("请手动运行 cmake --build --preset dev --target nautilus_world_tool")
        result = subprocess.run([self.tool, action, root, candidate], capture_output=True, timeout=30)
        if result.returncode:
            raise ValueError(result.stderr.decode(errors="replace").strip() or "世界装配或恢复失败")
