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
import prepare_assets as art
from merge_animations import pack_glb, unpack_glb, merge_animations
from retarget_animations import norm, mul, inv, rotate, sample


class LocalArtTest(unittest.TestCase):
    def test_presentation(self):
        catalog, data = art.read_manifest(art.CATALOG), art.read_manifest(art.PRESENTATION)
        models = art.resolve_models(catalog, data)
        self.assertEqual({m["id"] for m in models}, set(data["assets"]["bindings"]))
        models_with_new_id = art.resolve_models(catalog, data | {"buildings": {"42": "warehouse", "47": "warehouse"}})
        self.assertEqual(models, models_with_new_id)
        for changes in ({"schema_version": 2}, {"assets": {}}, {"equipment": []},
                        {"buildings": {}}, {"buildings": {"0": "bench"}}, {"buildings": {"42": "missing"}}):
            with self.assertRaises(ValueError):
                art.resolve_models(catalog, data | changes)
        data["equipment"][0]["parts"][0]["size_m"][1] = 0
        with self.assertRaises(ValueError):
            art.resolve_models(catalog, data)

    def test_merge_animation(self):
        base = {"asset": {"version": "2.0"}, "nodes": [{"name": "root"}],
                "buffers": [{}], "bufferViews": [], "accessors": []}
        source = {"asset": {"version": "2.0"}, "nodes": [{"name": "unused"}, {"name": "root"}],
                  "buffers": [{}],
                  "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 8},
                                  {"buffer": 0, "byteOffset": 8, "byteLength": 24}],
                  "accessors": [{"bufferView": 0, "componentType": 5126, "count": 2, "type": "SCALAR"},
                                {"bufferView": 1, "componentType": 5126, "count": 2, "type": "VEC3"}],
                  "animations": [{"name": "Dodge_Forward", "channels": [{"sampler": 0, "target": {"node": 1, "path": "translation"}}],
                                  "samplers": [{"input": 0, "output": 1, "interpolation": "LINEAR"}]}]}
        a = pack_glb(base, bytearray())
        raw = bytearray(struct.pack("<8f", 0, 1, 0, 0, 0, 0, 0, 1))
        b = pack_glb(source, raw)
        merged = merge_animations(a, [(b, ["Dodge_Forward"])])
        doc, data = unpack_glb(merged)
        self.assertEqual(doc["animations"][0]["channels"][0]["target"]["node"], 0)
        self.assertEqual(data, raw)
        self.assertEqual(merged, merge_animations(a, [(b, ["Dodge_Forward"])]))
        with self.assertRaises(ValueError):
            merge_animations(a, [(b, ["missing"])])

    def test_retarget_rotation_math(self):
        from math import sqrt
        q = (0, 0, sqrt(.5), sqrt(.5))
        self.assertAlmostEqual(rotate(q, (1,0,0))[1], 1)
        self.assertAlmostEqual(mul(q, inv(q))[3], 1)
        middle = sample(([0.,1.],[(0,0,0,1),q],"LINEAR"),.5,True)
        self.assertAlmostEqual(sum(x*x for x in middle),1)
        self.assertAlmostEqual(rotate(middle,(1,0,0))[0],sqrt(.5))
        self.assertAlmostEqual(rotate(middle,(1,0,0))[1],sqrt(.5))

    def test_missing_and_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cache, output, catalog = root / "cache", root / "site", root / "catalog.yaml"
            source_root, presentation = root / "assets", root / "presentation.yaml"
            data = struct.pack("<4sII", b"glTF", 2, 12)
            sha = hashlib.sha1(b"blob 12\0" + data).hexdigest()
            item = {"id": "test.fixture", "category": "test", "source_path": "test/fixture.glb", "file": "fixture.glb", "size": len(data),
                    "blob_sha": sha, "license": "CC0-1.0", "repo": "example/assets",
                    "commit": "fixed", "path": "sample.glb"}
            catalog.write_text(json.dumps({"schema_version": 1, "models": [item]}))
            fixture = {"asset_id": "test.fixture", "height_m": 1.5, "rotation_rad": 0}
            binding = {"schema_version": 1, "assets": {"scene_assets": {}, "bindings": {"fixture": fixture}},
                       "buildings": {"42": "warehouse"},
                       "equipment": [{"visual": "fixture", "anchor": "head", "parts": [
                           {"size_m": [1, 1, 1], "position_m": [0, 0, 0], "rotation_z_rad": 0, "color": "#ffffff"}]}]}
            presentation.write_text(json.dumps(binding))
            catalog.with_name("README.md").write_text("test")
            with patch.object(art, "CACHE", cache), patch.object(art, "CATALOG", catalog), patch.object(art, "DEFAULT_OUTPUT", output), patch.object(art, "ASSET_ROOT", source_root), patch.object(art, "PRESENTATION", presentation):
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
                self.assertFalse(source_root.exists())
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
                self.assertFalse(source_root.exists())
                self.assertEqual(run()[0], 0)
                self.assertEqual((output / "fixture.glb").read_bytes(), data)
                canonical = source_root / "test/fixture.glb"
                self.assertEqual(canonical.read_bytes(), data)
                published = json.loads((output / "catalog.json").read_text())["models"][0]
                self.assertEqual(published["id"], "fixture")
                self.assertEqual(published["asset_id"], "test.fixture")
                self.assertEqual(published["height"], 1.5)
                cached.unlink()
                self.assertEqual(run()[0], 0)  # 复用统一资源库
                canonical.unlink()
                self.assertEqual(run()[0], 0)  # 复用已发布的有效文件
                self.assertEqual(run("--print-commands")[1], "")
                fixture["rig"] = {"root_bone": "root", "main_hand": "handslot.r",
                                  "hand_slots": ["handslot.r", "handslot.l"], "hidden_nodes": ["Knife"],
                                  "grip_offset_m": [0, 0, 0], "grip_quaternion": [0, 0, 0, 1]}
                presentation.write_text(json.dumps(binding))
                self.assertEqual(run()[0], 0)
                self.assertEqual(json.loads((output / "catalog.json").read_text())["models"][0]["rig"], fixture["rig"])
                fixture["rig"]["main_hand"] = "missing"
                presentation.write_text(json.dumps(binding))
                self.assertEqual(run("--check")[0], 1)
                del fixture["rig"]
                fixture["asset_id"] = "missing.id"
                presentation.write_text(json.dumps(binding))
                self.assertEqual(run("--check")[0], 1)
                self.assertEqual(run()[0], 1)


if __name__ == "__main__":
    unittest.main()
