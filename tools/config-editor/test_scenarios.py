"""用宿主命令记录验证预设的操作范围、执行顺序和中途失败提示。"""
import math
import unittest

from scenarios import request


class Session:
    def __init__(self):
        self.calls = []
        self.players = {11: 1, 22: 1}
        self.destinations = [dict(kind=0, instance=0, planet=7), dict(kind=0, instance=6),
                             dict(kind=0, instance=5), dict(kind=1, instance=8)]
        self.buildings = []
        self.reject = None

    def debug(self, command):
        self.calls.append(command)
        action, player = command["action"], command["player"]
        if player not in self.players:
            raise ValueError("指定玩家不在线")
        if self.reject == action:
            raise ValueError("宿主拒绝")
        if action == "inspect":
            instance = self.players[player]
            return dict(instance=instance, kind=int(instance == 8), entity=42, radius=100,
                        destinations=self.destinations, entities=[], buildings=self.buildings,
                        players=[dict(player=p, instance=i) for p, i in self.players.items()],
                        attributes=dict(max_health=87))
        if action == "teleport" and "instance" in command:
            self.players[player] = command["instance"]
        if action == "spawn":
            return dict(entity=71)
        if action == "build":
            return dict(building=99)
        return {}


class ScenarioTest(unittest.TestCase):
    def setUp(self):
        self.session = Session()

    def run_preset(self, key, player=11):
        result = request(self.session, dict(id=key, player=player))
        self.assertTrue(result["message"])

    def commands(self, action):
        return [row for row in self.session.calls if row["action"] == action]

    def test_all_presets(self):
        catalog = request(self.session, {})["scenarios"]
        self.assertFalse(self.session.calls)
        self.assertEqual([row["id"] for row in catalog],
                         ["open", "combat", "equipment", "production", "trade", "multiplayer", "space"])
        for row in catalog:
            self.assertTrue(row["title"] and row["description"])
            self.run_preset(row["id"])
        self.assertEqual(self.session.players, {11: 8, 22: 1})
        self.assertTrue(all(row["player"] == 11 for row in self.session.calls))
        self.assertEqual({row["action"] for row in self.session.calls},
                         {"inspect", "teleport", "health", "spawn", "give", "build", "production", "gold"})
        self.assertEqual(self.commands("health")[0]["hp"], 87)
        self.assertEqual([row["definition"] for row in self.commands("spawn")], ["nautilus_beast"])
        self.assertEqual([row["definition"] for row in self.commands("give")],
                         ["nautilus_shield", "nautilus_helmet", "nautilus_farmland", "nautilus_seed", "nautilus_berry"])
        self.assertEqual(self.commands("build")[0]["kind"], 4)
        self.assertEqual([(row["building"], row["start"]) for row in self.commands("production")],
                         [(99, True), (99, False)])
        self.assertEqual(self.commands("gold")[0]["count"], 10)

    def test_invalid_requests_and_offline_player(self):
        for data in (None, [], {"player": 11}, {"id": "space"}, {"id": "remove", "player": 11},
                     {"id": "space", "player": 11, "instance": 8}, {"id": [], "player": 11}):
            with self.assertRaises(ValueError):
                request(self.session, data)
        for player in (False, 0, -1, "11", 2**53, 11.0):
            with self.assertRaises(ValueError):
                self.run_preset("space", player)
        self.assertFalse(self.session.calls)
        with self.assertRaisesRegex(ValueError, "不在线"):
            self.run_preset("trade", 44)
        self.assertEqual(len(self.session.calls), 1)

    def test_meet_on_same_public_line(self):
        self.run_preset("multiplayer", 11)
        self.run_preset("multiplayer", 22)
        self.run_preset("multiplayer", 22)
        self.assertEqual(self.session.players, {11: 5, 22: 5})
        self.assertEqual(len(self.commands("teleport")), 2)

    def test_combat_avoids_other_players(self):
        self.session.players[22] = 6
        self.run_preset("combat")
        self.assertEqual(self.session.players, {11: 5, 22: 6})
        self.session.players[33] = 5
        with self.assertRaisesRegex(ValueError, "公共地表"):
            self.run_preset("combat")
        self.assertEqual(len(self.commands("spawn")), 1)

    def test_combat_stops_if_another_player_arrives(self):
        debug = self.session.debug

        def join_during_teleport(command):
            result = debug(command)
            if command["action"] == "teleport":
                self.session.players[22] = self.session.players[11]
            return result

        self.session.debug = join_during_teleport
        with self.assertRaisesRegex(ValueError, "已完成.*有其他玩家进入"):
            self.run_preset("combat")
        self.assertFalse(self.commands("spawn"))
        self.assertFalse(self.commands("health"))

    def test_no_space(self):
        self.session.destinations.pop()
        with self.assertRaisesRegex(ValueError, "太空"):
            self.run_preset("space")
        self.assertFalse(self.commands("teleport"))

    def test_open_area_avoids_existing_buildings(self):
        self.session.players[11] = 8
        self.run_preset("open")
        first = self.commands("teleport")[-1]
        self.assertAlmostEqual(math.hypot(first["x"], first["y"], first["z"]), 1)
        self.assertLess(math.acos(first["y"]) * 100, 11)
        self.session.buildings.append(dict(building=8, x=first["x"], y=first["y"], z=first["z"]))
        self.run_preset("open")
        self.assertNotEqual(self.commands("teleport")[-1], first)
        self.assertFalse(self.commands("remove"))

    def test_partial_failure_stops_queue(self):
        self.session.reject = "production"
        with self.assertRaisesRegex(ValueError, "已完成.*发放灵田套件.*发放种子.*建造灵田.*宿主拒绝"):
            self.run_preset("production")
        self.assertEqual(len(self.commands("production")), 1)


if __name__ == "__main__":
    unittest.main()
