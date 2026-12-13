import copy
import json
from pathlib import Path
import unittest

from godot_config import validate


ROOT = Path(__file__).resolve().parents[2]
GODOT = ROOT / "engines/godot/nautilus"
PRESENTATION = "config/presentation.yaml"


def load(path):
    if path == PRESENTATION:
        source = ROOT / "games/nautilus" / path
    else:
        source = (GODOT if path == "input_defaults.yaml" else GODOT / "project") / path
    lines = source.read_text(encoding="utf-8").splitlines()
    return json.loads("\n".join(line for line in lines if not line.lstrip().startswith("#")))


class GodotConfigTest(unittest.TestCase):
    def test_client_defaults(self):
        for path, invalid in {
            "input_behavior.yaml": {"camera_look_up_deg": 86, "double_tap_window_s": 0.04, "lock_range_m": 0},
            "input_defaults.yaml": {"jump": {"label": "跳跃", "keys": ["KeyW"]}},
            "combat_feedback.yaml": {"debug_enabled": 1, "particle_count": 0.5, "debug_sample_limit": 513,
                                     "camera_shake_m": float("inf"), "trail_max_samples": 1},
            "movement_visual.yaml": {"jump_prepare_idle_weight": 2, "roll_turn_in_phase": 0.9, "jump_prepare_clip": ""},
            "render_performance.yaml": {"tile_m": 0, "pool_limit": 1025, "shadow_distance_m": -1},
        }.items():
            base = load(path)
            validate(path, base, base, True)
            for key, bad in invalid.items():
                with self.subTest(path=path, key=key), self.assertRaises(ValueError):
                    validate(path, {**base, key: bad}, base, False)

    def test_presentation(self):
        base = load(PRESENTATION)
        data = copy.deepcopy(base)
        player = data["assets"]["bindings"]["player"]
        player["height_m"] = 1.9
        player["rig"]["grip_quaternion"] = [0, 1, 0, 0]
        validate(PRESENTATION, data, base, True)
        player["rig"]["grip_quaternion"] = [0] * 4
        with self.assertRaises(ValueError):
            validate(PRESENTATION, data, base, True)
        player["rig"]["grip_quaternion"] = [0, 1, 0, 0]
        player["rig"]["main_hand"] = "hand_l"
        with self.assertRaises(ValueError):
            validate(PRESENTATION, data, base, True)
        validate(PRESENTATION, data, base, False)
        data["equipment"][0]["parts"][0]["size_m"][0] = 0
        with self.assertRaises(ValueError):
            validate(PRESENTATION, data, base, False)

    def test_imported_clip(self):
        path = "movement_visual.yaml"
        base = load(path)
        changed = {**base, "jump_prepare_clip": "idle_loop"}
        validate(path, changed, base, False)
        with self.assertRaises(ValueError):
            validate(path, changed, base, True)


if __name__ == "__main__":
    unittest.main()
