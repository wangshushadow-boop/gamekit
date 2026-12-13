"""Nautilus 配置编辑器。默认仅本机访问，写回开发目录须显式启用。"""
import argparse
import hashlib
import hmac
import json
import os
from pathlib import Path
import secrets
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

try:
    import yaml
except ImportError:
    sys.exit("缺少 PyYAML，请手动运行 sudo apt install python3-yaml")

from session import Conflict, Session
import godot_config
import threejs_config
from documents import inspect_document, parse_client
from catalog import CLIENTS, describe
from world_saves import WorldSaves
import scenarios

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
WEB = HERE / "web"
LIMIT = 96 * 1024


def project_files(root):
    game = root / "games/nautilus"
    godot = root / "engines/godot/nautilus"
    files = {p.relative_to(game).as_posix(): p for p in sorted((game / "config").rglob("*.yaml"))}
    for key in CLIENTS:
        if key.startswith("config/"):
            continue
        if key == "threejs/camera.yaml":
            files[key] = root / "engines/threejs/nautilus/config/camera.yaml"
        else:
            files[key] = (godot if key == "input_defaults.yaml" else godot / "project") / key
    return files


def read_source(file):
    return file.read_bytes().decode("utf-8")


def debug_choices(sources):
    # 显示运行中实际装配的定义，抽象模板不出现在发放和生成菜单中。
    choices = dict(actors=[], items=[], buildings=[])
    for group, names in (("actors", ("monsters", "npcs", "bosses")),
                         ("items", ("inventory",)), ("buildings", ("buildings",))):
        for name in names:
            source = sources[f"config/definitions/{group}/{name}.yaml"]
            definitions = yaml.safe_load(source)["definitions"]
            by_id = {row["id"]: row for row in definitions}
            for row in definitions:
                if row.get("abstract"):
                    continue
                entry = dict(id=row["id"], name=row.get("name", row["id"]))
                if group == "buildings":
                    parent = row
                    for _ in definitions:
                        if "production" in parent or "extends" not in parent:
                            break
                        parent = by_id[parent["extends"]]
                    entry["production"] = parent.get("production") is not None
                choices[group].append(entry)
    return choices


def write_source(file, old, source):
    # 在原目录写临时文件，替换前再次检查磁盘版本，保留原有换行和访问权限。
    normalized = source.replace("\r\n", "\n")
    if "\r\n" in old:
        normalized = normalized.replace("\n", "\r\n")
    with tempfile.NamedTemporaryFile(dir=file.parent, delete=False) as output:
        tmp = Path(output.name)
        try:
            output.write(normalized.encode())
            output.flush()
            os.fsync(output.fileno())
            output.close()
            shutil.copymode(file, tmp)
            if read_source(file) != old:
                raise Conflict("项目文件已被修改")
            os.replace(tmp, file)
        finally:
            tmp.unlink(missing_ok=True)
    return normalized


class Editor:
    def __init__(self, root, checker, session=None, writable=False, worlds=None):
        self.worlds = worlds
        self.files = project_files(root)
        self.root = root.resolve()
        self.session = session
        self.writable = writable
        self.checker = checker
        self.defaults = self.disk()
        self.lock = threading.Lock()
        if session:
            _, self.baseline = session.snapshot()
            if self.baseline.keys() != self.defaults.keys():
                raise ValueError("项目和运行中服务端的配置目录不一致，请同步构建")
        else:
            self.baseline = self.defaults

    def disk(self):
        docs = {}
        for key, file in self.files.items():
            if file.is_symlink() or file.resolve() != file or not file.is_relative_to(self.root):
                raise ValueError("配置目录不允许链接到其他路径")
            docs[key] = read_source(file)
        return docs

    def check_project(self, sources):
        if not self.checker.is_file():
            raise ValueError("缺少离线校验器，请手动运行 cmake --build --preset dev --target nautilus_config_check")
        with tempfile.TemporaryDirectory() as tmp:
            for key, source in sources.items():
                if key.startswith("config/"):
                    target = Path(tmp) / key
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(source.encode())
            result = subprocess.run([self.checker, tmp], capture_output=True, timeout=20)
            if result.returncode:
                raise ValueError(result.stderr.decode(errors="replace").strip() or "项目配置装配失败")

    def request(self, action, data):
        with self.lock:
            return self._request(action, data)

    def _request(self, action, data):
        if action in ("world", "debug", "monitor", "scenario"):
            return self.develop(action, data)
        if action not in ("catalog", "read", "inspect", "validate", "save", "apply"):
            raise ValueError("不支持的操作")
        if action == "save" and not self.writable:
            raise PermissionError("项目写入未开启")
        if action == "apply" and not self.session:
            raise ValueError("尚未连接游戏服务端")
        disk = self.disk()
        seq, live = self.session.snapshot() if self.session else (0, {})
        current = live or disk
        if action == "catalog":
            files = [dict(path=k, source=current[k], **describe(k)) for k in self.files]
            files.sort(key=lambda item: (item["group"] != "游戏规则", item["group"], item["path"]))
            return dict(online=bool(self.session), writable=self.writable, dev=bool(self.worlds),
                        choices=debug_choices(current) if self.worlds else {}, files=files)
        key = data.get("path")
        if key not in self.files:
            raise ValueError("未知配置文件")

        def revision():
            # 包括当前文件内容，世界重启后即便版本号重复也能检测出基线变化。
            raw = json.dumps([seq, disk[key], live.get(key)], ensure_ascii=False)
            return hashlib.sha256(raw.encode()).hexdigest()

        if action not in ("read", "inspect") and data.get("revision") != revision():
            raise Conflict("配置已被修改，请刷新后合并草稿")
        source = current[key] if action == "read" else data.get("source")
        if not isinstance(source, str) or not source.strip() or len(source.encode()) > LIMIT:
            raise ValueError("需要非空的 UTF-8 文档，最大 96 KiB")
        edit = data.get("edit") if action == "inspect" else None
        source, fields = inspect_document(key, source, self.baseline[key], current, edit)
        if action == "inspect":
            return dict(source=source, fields=fields)
        if action != "read":
            online = self.session is not None and action != "save"
            if key in CLIENTS:
                engine = threejs_config if key in ("config/input.yaml", "threejs/camera.yaml") else godot_config
                base = self.baseline if online else self.defaults
                engine.validate(key, parse_client(source), parse_client(base[key]), online)
            if online:
                seq = self.session.submit(key, source, seq, validate=action == "validate")
                if action == "apply":
                    live[key] = source
            else:
                self.check_project({**disk, key: source})
                if action == "save":
                    saved = write_source(self.files[key], disk[key], source)
                    disk[key] = source = saved
        return dict(path=key, source=source, fields=fields, revision=revision(),
                    baseline=self.baseline[key], saved=disk[key], live=live.get(key))

    def develop(self, action, data):
        if not self.worlds:
            raise PermissionError("请使用本机开发工具")
        if action == "world":
            if self.session:
                if data.get("action") == "snapshot":
                    self.session.debug({"action": "checkpoint"})
                elif data.get("action") != "list":
                    raise Conflict("请关闭游戏后单独打开网页工具，再新建或恢复世界")
            return self.worlds.request(data)
        if not self.session:
            raise ValueError("请先用开发脚本启动世界")
        if action == "scenario":
            return scenarios.request(self.session, data)
        if action == "monitor":
            return self.session.debug({"action": "monitor"})
        if data.get("action") in ("monitor", "checkpoint"):
            raise ValueError("无效的调试操作")
        return self.session.debug(data)


class Handler(BaseHTTPRequestHandler):
    def reply(self, code, data, mime="application/json"):
        if not isinstance(data, bytes):
            data = json.dumps(data, ensure_ascii=False, allow_nan=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", mime + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", "default-src 'self'; frame-ancestors 'none'; base-uri 'none'")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/favicon.ico":
            return self.reply(204, b"")
        key = "index.html" if self.path == "/" else self.path[1:]
        files = {"index.html": "text/html", "editor.js": "text/javascript",
                 "model.mjs": "text/javascript", "editor.css": "text/css",
                 "debug.mjs": "text/javascript", "debug.css": "text/css"}
        if key not in files:
            return self.reply(404, {"error": "资源不存在"})
        self.reply(200, (WEB / key).read_bytes(), files[key])

    def do_POST(self):
        supplied = self.headers.get("Authorization", "").encode()
        if not hmac.compare_digest(supplied, self.server.authorization):
            return self.reply(401, {"error": "请输入有效的管理令牌"})
        origin = self.headers.get("Origin")
        scheme = "https" if isinstance(self.connection, ssl.SSLSocket) else "http"
        if origin and origin != scheme + "://" + self.headers.get("Host", ""):
            return self.reply(403, {"error": "拒绝跨站请求"})
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 512 * 1024 or self.headers.get_content_type() != "application/json":
                raise ValueError("需要 JSON 请求，请检查请求大小")
            data = json.loads(self.rfile.read(size))
            if not isinstance(data, dict) or not self.path.startswith("/api/"):
                raise ValueError("无效请求")
            self.reply(200, self.server.editor.request(self.path[5:], data))
        except Conflict as error:
            self.reply(409, {"error": str(error)})
        except PermissionError as error:
            self.reply(403, {"error": str(error)})
        except (OSError, subprocess.TimeoutExpired) as error:
            self.reply(503, {"error": "无法访问项目或游戏服务端：" + str(error)})
        except (ValueError, TypeError, KeyError, IndexError, AttributeError, RecursionError, yaml.YAMLError) as error:
            self.reply(400, {"error": str(error) or "配置结构有误"})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--listen", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--server-port", type=int, help="连接同一 Linux 用户下的 Nautilus 服务端")
    mode.add_argument("--local", action="store_true", help="启动时尝试连接本机 28777，未启动世界时离线编辑")
    parser.add_argument("--open-browser", action="store_true", help="在本机默认浏览器中打开编辑器")
    parser.add_argument("--write-project", action="store_true")
    parser.add_argument("--dev", action="store_true", help="启用本机世界管理与运行时调试")
    parser.add_argument("--save", type=Path, help="当前世界的 SQLite 文件")
    parser.add_argument("--data", type=Path, help="与服务端一致的游戏数据目录")
    parser.add_argument("--world-tool", type=Path, default=ROOT / "build/native/games/nautilus/nautilus_world_tool")
    parser.add_argument("--checker", type=Path, default=ROOT / "build/native/games/nautilus/nautilus_config_check")
    parser.add_argument("--cert")
    parser.add_argument("--key")
    args = parser.parse_args()
    worlds = None
    if args.dev:
        if args.listen != "127.0.0.1" or not sys.platform.startswith("linux"):
            parser.error("调试仅支持本机 Linux 或 WSL")
        if not args.save or not args.data:
            parser.error("调试需要指定 --save 与 --data")
        worlds = WorldSaves(args.save, args.data.resolve(), args.world_tool.resolve())
    if args.listen != "127.0.0.1" and (args.write_project or not (args.cert and args.key)):
        parser.error("远程访问必须提供 --cert 和 --key，并关闭项目写入")
    if (args.local or args.open_browser) and args.listen != "127.0.0.1":
        parser.error("自动连接和打开浏览器仅用于本机开发")
    if (args.server_port or args.local) and not sys.platform.startswith("linux"):
        parser.error("联机管理需要在游戏服务端所在 Linux 或 WSL 中启动")
    port = 28777 if args.local else args.server_port
    if port is not None and not 1 <= port <= 65535:
        parser.error("游戏服务端口必须为 1 到 65535")
    session = Session(port) if port else None
    try:
        if worlds and session:
            try:
                session.debug({"action": "monitor"})
            except ValueError:
                # 单独打开工具时也可能遇到普通游玩宿主。此时只展示可用的配置界面。
                worlds = None
        editor = Editor(ROOT, args.checker.resolve(), session, args.write_project, worlds)
    except ConnectionRefusedError:
        if not args.local:
            sys.exit("未连接到游戏服务端，请检查端口、系统账户及游戏版本")
        editor = Editor(ROOT, args.checker.resolve(), writable=args.write_project, worlds=worlds)
        print("当前为离线编辑。启动本机世界后，重新打开配置工具即可在线调参。")
    token = secrets.token_urlsafe(32)
    with ThreadingHTTPServer((args.listen, args.port), Handler) as http:
        http.editor = editor
        http.authorization = ("Bearer " + token).encode()
        scheme = "http"
        if args.cert:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(args.cert, args.key)
            http.socket = context.wrap_socket(http.socket, server_side=True)
            scheme = "https"
        url = f"{scheme}://{args.listen}:{http.server_port}/#token={token}"
        print(url, flush=True)
        if args.open_browser:
            # 给 WSL 的本机端口转发留出启动时间。浏览器不可用时仍可复制终端地址。
            def launch():
                if os.environ.get("WSL_DISTRO_NAME") and shutil.which("explorer.exe"):
                    subprocess.run(["explorer.exe", url], check=False)
                else:
                    import webbrowser
                    webbrowser.open(url)
            opener = threading.Timer(1.5, launch)
            opener.daemon = True
            opener.start()
        http.serve_forever()


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as exc:
        sys.exit(f"配置管理启动失败，请检查路径、服务端和端口：{exc}")
    except KeyboardInterrupt:
        pass
