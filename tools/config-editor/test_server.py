"""以真实 HTTP 请求验证权限、离线装配、原子保存和版本冲突。测试不改工作区配置。"""
import json
import os
from pathlib import Path
import shutil
import tempfile
import threading
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen

from server import Editor, Handler, ROOT, ThreadingHTTPServer, project_files


class QuietHandler(Handler):
    def log_message(self, *args):
        pass


class ServiceTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace = tempfile.TemporaryDirectory()
        cls.addClassCleanup(workspace.cleanup)
        cls.root = Path(workspace.name).resolve()
        for file in project_files(ROOT).values():
            target = cls.root / file.relative_to(ROOT)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(file, target)
        cls.checker = Path(os.environ.get("NAUTILUS_CHECKER", ROOT / "build/native/games/nautilus/nautilus_config_check"))
        cls.http = ThreadingHTTPServer(("127.0.0.1", 0), QuietHandler)
        cls.http.authorization = b"Bearer fixture"
        cls.http.editor = Editor(cls.root, cls.checker)
        threading.Thread(target=cls.http.serve_forever, daemon=True).start()
        cls.addClassCleanup(cls.http.server_close)
        cls.addClassCleanup(cls.http.shutdown)

    def post(self, endpoint, body=None, expected=200, token="fixture", origin=None):
        headers = {"Authorization": "Bearer " + token, "Content-Type": "application/json"}
        if origin:
            headers["Origin"] = origin
        req = Request(f"http://127.0.0.1:{self.http.server_port}/api/{endpoint}",
                      json.dumps(body or {}).encode(), headers)
        try:
            result = urlopen(req, timeout=25)
        except HTTPError as error:
            result = error
        with result:
            payload = json.load(result)
            self.assertEqual(result.status, expected, payload.get("error"))
            return payload

    def test_permissions(self):
        for endpoint in ("debug", "scenario", "world", "monitor"):
            self.post(endpoint, expected=403)
        self.post("catalog", expected=401, token="invalid")
        self.post("catalog", expected=403, origin="https://other.invalid")
        self.post("save", expected=403)
        self.post("read", {"path": "config/../../README.md"}, 400)
        self.post("apply", expected=400)

    def test_full_catalog(self):
        listing = self.post("catalog")
        self.assertFalse(listing["online"])
        self.assertEqual(len(listing["files"]), 40)
        for entry in listing["files"]:
            key = entry["path"]
            with self.subTest(key=key):
                doc = self.post("read", {"path": key})
                self.assertEqual(doc["source"], entry["source"])
                self.assertTrue(doc["fields"])
                self.assertIsNone(doc["live"])

    def test_project(self):
        key = "config/motion.yaml"
        doc = self.post("read", {"path": key})
        candidate = self.post("inspect", {"path": key, "source": doc["source"],
                              "edit": {"path": "movement.sprint_speed", "op": "set", "value": 8.125}})
        self.assertIn("sprint_speed: 8.125 #", candidate["source"])
        self.assertEqual(self.post("read", {"path": key})["source"], doc["saved"])
        change = dict(path=key, source=candidate["source"], revision=doc["revision"])
        self.post("validate", change)
        editor = self.http.editor
        editor.writable = True
        try:
            self.post("save", {**change, "source": change["source"].replace("8.125", "-1")}, 400)
            saved = self.post("save", change)
            self.assertEqual(saved["saved"], candidate["source"])
            self.assertNotEqual(saved["revision"], doc["revision"])
            self.post("save", change, 409)
            with editor.files[key].open("ab") as output:
                output.write(b"\n")
            self.post("save", {**change, "revision": saved["revision"]}, 409)
        finally:
            editor.writable = False
            editor.files[key].write_bytes(doc["saved"].encode())

    def test_engine_validation(self):
        key = "threejs/camera.yaml"
        doc = self.post("read", {"path": key})
        self.post("validate", dict(path=key, revision=doc["revision"],
                  source=doc["source"].replace('"zoom_speed": 0.001', '"zoom_speed": -1')), 400)


if __name__ == "__main__":
    unittest.main()
