import json
import unittest

import yaml

from yaml_edit import edit_source


class YamlEditTest(unittest.TestCase):
    def test_set_and_reset_scalar(self):
        original = "名称: '甲' # 名称\r\nvalues: [1, 2]  # 范围\r\n"
        changed = edit_source(original, original, dict(path="values[1]", op="set", value=1e-6), False)
        self.assertEqual(yaml.safe_load(changed)["values"], [1, 1e-6])
        self.assertEqual(edit_source(changed, original, dict(path="values[1]", op="reset"), False), original)
        for value in ("true", "中 # 文: \n'引号'", True, None, 0):
            changed = edit_source(original, original, dict(path="名称", op="set", value=value), False)
            self.assertEqual(yaml.safe_load(changed)["名称"], value)
            self.assertEqual(changed.split(" # 名称", 1)[1], original.split(" # 名称", 1)[1])

    def test_json_with_comments(self):
        source = '# 配置\n{"keys": [\n  # 首项\n  "W",\n  # 次项\n  "Up"\n]}\n'
        for edit, keys in [
            (dict(path="keys[0]", op="remove"), ["Up"]),
            (dict(path="keys[0]", op="set", value='中"文'), ['中"文']),
            (dict(path="keys", op="add"), ['中"文'] * 2),
            (dict(path="keys[1]", op="remove"), ['中"文']),
            (dict(path="keys[0]", op="remove"), []),
            (dict(path="keys", op="add", value={"id": True}), [{"id": True}]),
        ]:
            source = edit_source(source, "", edit, True)
            raw = "\n".join(s for s in source.splitlines() if not s.lstrip().startswith("#"))
            self.assertEqual(json.loads(raw), {"keys": keys})
            self.assertIn("# 配置", source)
            self.assertIn("# 次项", source)

    def test_asset_id_contains_dot(self):
        source = '{"animations":{"animations.quaternius_ual2":{"clips":["idle"]}}}'
        edit = dict(path="animations.animations.quaternius_ual2.clips[0]", op="set", value="walk")
        self.assertEqual(edit_source(source, "", edit, True), source.replace("idle", "walk"))

    def test_empty_scalar_and_multiline(self):
        source = "name: # 名称\ndescription: | # 说明\n  原文\n  第二行\ncount: 1\n"
        source = edit_source(source, "", dict(path="name", op="set", value="测试"), False)
        source = edit_source(source, "", dict(path="description", op="set", value="修改"), False)
        self.assertEqual(yaml.safe_load(source), {"name": "测试", "description": "修改", "count": 1})
        self.assertIn("# 名称", source)
        self.assertIn("# 说明", source)

    def test_block_array(self):
        original = ("items: # 物件\r\n  - id: 1 # 编号\r\n    tags: [a, b] # 类别\r\n"
                    "  - id: 2 # 编号\r\n    tags:\r\n      - c # 特殊\r\n# 数量\r\ncount: 2")
        changed = edit_source(original, "", dict(path="items", op="add"), False)
        self.assertEqual(changed.count("- c # 特殊\r\n"), 2)
        self.assertEqual(changed.count("# 数量"), 1)
        removed = edit_source(changed, "", dict(path="items[1]", op="remove"), False)
        self.assertEqual(removed, original)
        removed = edit_source(removed, "", dict(path="items[0]", op="remove"), False)
        removed = edit_source(removed, "", dict(path="items[0]", op="remove"), False)
        self.assertEqual(yaml.safe_load(removed), {"items": [], "count": 2})
        self.assertEqual(edit_source(removed, original, dict(path="items", op="reset"), False), original)

    def test_flow_array(self):
        for items in ("[{id: 1}, {id: 2}]", "[{id: 1}, {id: 2},]", "\n  - {id: 1}\n  - {id: 2}"):
            source = "items: " + items + " # 物件"
            for index in range(3):
                added = edit_source(source, "", dict(path="items", op="add", value={"id": 3}), False)
                result = edit_source(added, "", dict(path=f"items[{index}]", op="remove"), False)
                self.assertEqual(yaml.safe_load(result)["items"], [{"id": x + 1} for x in range(3) if x != index])

    def test_reset_array_after_layout_change(self):
        original = "items:\n  - id: 1\n  - id: 2\n"
        restored = edit_source("items: [] # 物件", original, dict(path="items", op="reset"), False)
        self.assertEqual(yaml.safe_load(restored), yaml.safe_load(original))
        self.assertIn("# 物件", restored)

    def test_inherited(self):
        for source in ("definitions:\n  - id: child # 编号\n    extends: base # 父模板\n  - id: next\n",
                       "definitions: [{id: child, extends: base}]\n",
                       "definitions:\n  - id: child\n    attributes:\n      attack: 2 # 攻击"):
            path = "definitions[0].attributes.max_health"
            edit = dict(path=path, op="set", value=12, comment="生命上限，点")
            result = edit_source(source, "", edit, False, inherited=True)
            self.assertEqual(yaml.safe_load(result)["definitions"][0]["attributes"]["max_health"], 12)
            if "- id:" in source:
                self.assertIn("生命上限，点", result)
            restored = edit_source(result, "", dict(path=path, op="reset"), False, overridden=True)
            self.assertEqual(restored, source)

    def test_reset_array_override(self):
        source = "definitions:\n  - id: a\n    slots: [1, 2]\n    extends: base\n"
        result = edit_source(source, "", dict(path="definitions[0].slots", op="reset"), False,
                             overridden=True)
        self.assertEqual(result, source.replace("    slots: [1, 2]\n", ""))

    def test_invalid_edit(self):
        for edit in [dict(path="list", op="add"), dict(path="list[1]", op="remove"),
                     dict(path="list", op="set", value=3), dict(path="list", op="bad"),
                     dict(path="list", op="reset"), dict(path="list", op="remove")]:
            with self.assertRaises(ValueError):
                edit_source("list: []", "other: null", edit, False)


if __name__ == "__main__":
    unittest.main()
