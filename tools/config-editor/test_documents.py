import json
import unittest

from documents import inspect_document
from server import ROOT, project_files


ACTORS = "config/definitions/actors/"


def inspect(key, docs, edit=None):
    text, fields = inspect_document(key, docs[key], docs[key], docs, edit)
    return text, {f["path"]: f for f in fields}


class DocumentTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.docs = {key: path.read_text(encoding="utf-8") for key, path in project_files(ROOT).items()}

    def test_real_files(self):
        for key, source in self.docs.items():
            with self.subTest(key=key):
                result, fields = inspect_document(key, source, source, self.docs, None)
                self.assertEqual(result, source)
                self.assertEqual(len(fields), len({f["path"] for f in fields}))
                for field in fields:
                    self.assertTrue(field["label"] and field["timing"] and field["comment"], field)
                    if "options" in field:
                        self.assertIn(field["value"], field["options"], field["path"])
                json.dumps(fields, allow_nan=False)

    def test_cross_file_inheritance(self):
        key = ACTORS + "bosses.yaml"
        path = "definitions[0].attributes.max_stamina"
        _, fields = inspect(key, self.docs)
        self.assertEqual(fields[path]["inherited"], "wildlife_base")
        self.assertIn("体力", fields[path]["comment"])
        self.assertNotIn("definitions[0].abstract", fields)
        self.assertEqual(fields["definitions[0].attributes.attack"]["overridden"], "nautilus_beast")
        self.assertIn("actor_base", fields["definitions[0].extends"]["options"])
        self.assertIn("defend", fields["definitions[0].behavior_id"]["options"])
        text, fields = inspect(key, self.docs, dict(op="set", path=path, value=77, comment="污染"))
        self.assertNotIn("污染", text)
        self.assertEqual(fields[path]["value"], 77)
        self.assertEqual(fields[path]["overridden"], "wildlife_base")
        restored, fields = inspect(key, {**self.docs, key: text}, dict(op="reset", path=path))
        self.assertEqual(restored, self.docs[key])
        self.assertEqual(fields[path]["value"], 100)

    def test_options(self):
        _, fields = inspect("config/world.yaml", self.docs)
        self.assertEqual(fields["universe.home_type_id"]["options"], [1, 2, 3, 4])
        _, fields = inspect("config/definitions/spawns/spawns.yaml", self.docs)
        choices = fields["definitions[0].actors[0].definition_id"]["options"]
        self.assertIn("shell_guardian", choices)
        self.assertNotIn("wildlife_base", choices)
        self.assertNotIn("nautilus_player", choices)
        _, fields = inspect("config/runtime.yaml", self.docs)
        self.assertIn("keep", next(f["options"] for p, f in fields.items() if p.endswith("on_disconnect")))

    def test_copy_definition(self):
        key = ACTORS + "bosses.yaml"
        _, fields = inspect(key, self.docs, dict(op="add", path="definitions"))
        self.assertEqual(len(fields["definitions"]["value"]), 2)
        self.assertEqual(fields["definitions[1].id"]["value"], "shell_guardian")

    def test_inherited_role_and_array_replacement(self):
        key = ACTORS + "players.yaml"
        child = "config/progression.yaml"
        docs = {
            key: ("definitions:\n  - {id: player, extends: base, items: [a]}\n"
                  "  - {id: base, abstract: true, role: player, items: [b, c]}\n"),
            child: "player_definition_id: player\n",
        }
        _, fields = inspect(child, docs)
        self.assertEqual(fields["player_definition_id"]["options"], ["player"])
        _, fields = inspect(key, docs)
        self.assertEqual(fields["definitions[0].items"]["overridden"], "base")
        self.assertNotIn("definitions[0].items[1]", fields)

    def test_comments_and_scalar_types(self):
        key = "config/motion.yaml"
        source = ('# speed｜速度｜米每秒\nspeed: 1e-3\nname: "甲 # 乙" # 名称｜中文名\n'
                  'items: [yes, on, no, off, false, null, 0123] # 列表\n')
        _, fields = inspect(key, {key: source})
        self.assertEqual(fields["speed"]["label"], "速度")
        self.assertEqual(fields["speed"]["value"], .001)
        self.assertEqual(fields["name"]["comment"], "中文名")
        self.assertEqual(fields["items"]["value"], ["yes", "on", "no", "off", False, None, "0123"])
        self.assertEqual(fields["items[4]"]["type"], "boolean")
        self.assertEqual(fields["items[5]"]["type"], "null")

    def test_reject_invalid_documents(self):
        for source in ("a: &v [1]\nb: *v", "a: !!python/object:x {}", "a: .nan", "a: 1e999",
                       "a: 1\na: 2", "a.b: 1", "[]", "---\na: 1\n---\nb: 2",
                       "a: " + "[" * 100 + "]" * 100):
            with self.subTest(source=source), self.assertRaises(ValueError):
                inspect("config/world.yaml", {"config/world.yaml": source})
        for source in ('{"a":1,"a":2}', '{"a":NaN}', '{"a":false,}', 'key: value'):
            with self.subTest(source=source), self.assertRaises(ValueError):
                inspect("input_behavior.yaml", {"input_behavior.yaml": source})
        for rows in ("[1]", "[{id: a, extends: b}]", "[{id: a, extends: a}]"):
            key = ACTORS + "players.yaml"
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                inspect(key, {key: "definitions: " + rows})


if __name__ == "__main__":
    unittest.main()
