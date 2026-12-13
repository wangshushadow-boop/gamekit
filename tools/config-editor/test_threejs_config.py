import copy
import json
from pathlib import Path
import unittest

from threejs_config import validate


ROOT = Path(__file__).resolve().parents[2]


def load(path):
    lines = (ROOT / path).read_text(encoding="utf-8").splitlines()
    return json.loads("\n".join(line for line in lines if not line.lstrip().startswith("#")))


class ThreeJsConfigTest(unittest.TestCase):
    def test_input(self):
        path = "config/input.yaml"
        base = load("games/nautilus/" + path)
        candidate = copy.deepcopy(base)
        row = candidate["bindings"]["jump"]
        for keys in ([], ["KeyJ", "MouseBack"], ["F12"]):
            row["keys"] = keys
            validate(path, candidate, base, True)
        for keys in (["KeyW"], ["F13"], ["KeyJ", "KeyJ"], ["Escape"], [None], ["KeyY", "KeyJ", "KeyU"]):
            row["keys"] = keys
            with self.assertRaises(ValueError):
                validate(path, candidate, base, False)
        del candidate["bindings"]["jump"]
        with self.assertRaises(ValueError):
            validate(path, candidate, base, True)

    def test_camera(self):
        path = "threejs/camera.yaml"
        base = load("engines/threejs/nautilus/config/camera.yaml")
        validate(path, base, base, True)
        for group, key, value in (
            ("camera", "min_pitch", 1.4), ("camera", "max_pitch", 1.6),
            ("camera", "fit_margin", 0.9), ("camera", "damping", True),
            ("camera", "zoom_speed", float("inf")), ("universe", "point_max_px", 1),
            ("lod", "space_fade_start", 180), ("lod", "extra", 1)
        ):
            candidate = copy.deepcopy(base)
            candidate[group][key] = value
            with self.assertRaises(ValueError):
                validate(path, candidate, base, True)


if __name__ == "__main__":
    unittest.main()
