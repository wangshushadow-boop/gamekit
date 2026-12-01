"""离线单元测试：资源缺失、损坏、命令提示与本地复制。"""
import contextlib
import hashlib
import io
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch
import prepare_nautilus_art as art


class LocalArtTest(unittest.TestCase):
    def test_missing_and_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cache, output, catalog = root / "cache", root / "site", root / "catalog.json"
            data = struct.pack("<4sII", b"glTF", 2, 12)
            sha = hashlib.sha1(b"blob 12\0" + data).hexdigest()
            item = {"id": "fixture", "file": "fixture.glb", "size": len(data),
                    "blob_sha": sha, "license": "CC0-1.0", "repo": "example/assets",
                    "commit": "fixed", "path": "sample.glb"}
            catalog.write_text(json.dumps({"models": [item]}))
            catalog.with_name("README.md").write_text("test")
            with patch.object(art, "CACHE", cache), patch.object(art, "CATALOG", catalog), patch.object(art, "DEFAULT_OUTPUT", output):
                def run(*args):
                    stdout, stderr = io.StringIO(), io.StringIO()
                    with patch("sys.argv", ["prepare_nautilus_art.py", *args]), contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                        code = art.main()
                    return code, stdout.getvalue(), stderr.getvalue()

                code, _, error = run("--check")
                self.assertEqual(code, 1)
                self.assertIn("curl -fL", error)
                self.assertFalse(cache.exists())
                self.assertFalse(output.exists())
                code, commands, _ = run("--print-commands")
                self.assertEqual(code, 0)
                self.assertIn("https://raw.githubusercontent.com/example/assets/fixed/sample.glb", commands)
                self.assertFalse(cache.exists())
                cache.mkdir()
                cached = cache / (sha + ".glb")
                cached.write_bytes(b"bad")
                self.assertEqual(run()[0], 1)
                self.assertFalse(output.exists())
                cached.write_bytes(data)
                self.assertEqual(run("--check")[0], 0)
                self.assertFalse(output.exists())
                self.assertEqual(run()[0], 0)
                self.assertEqual((output / "fixture.glb").read_bytes(), data)
                cached.unlink()
                self.assertEqual(run()[0], 0)  # 复用已发布的有效文件
                self.assertEqual(run("--print-commands")[1], "")


if __name__ == "__main__":
    unittest.main()
