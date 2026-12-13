"""在线调试预设。每一步都由当前宿主校验和执行。"""
import math


PRESETS = {
    "open": ("空旷星球", "前往出生区附近的开阔地，保留原有生物和建筑。"),
    "combat": ("怪物战斗", "前往无人占用的公共分线，回满生命并生成一只壳角兽。"),
    "equipment": ("装备试穿", "将木盾和头盔各放入背包一件，可在游戏里试穿。"),
    "production": ("建造与生产", "发放灵田套件和种子，建一块私人灵田并完成一轮种植。"),
    "trade": ("商店交易", "前往营地商店，获得 10 枚金币和 2 颗可出售的浆果。"),
    "multiplayer": ("多人会合", "进入首条公共地表分线。为每位参与者分别运行一次。"),
    "space": ("太空移动", "前往太空实例，测试移动和场景切换。"),
}


def landing(state, key):
    # 出生区以北极为中心，避开住宅、停泊飞船和初始资源点。坐标单位为米。
    sites = [(-9, 4), (9, 4), (-10, -1), (10, -1), (-8, 7), (8, 7)]
    clearance = 4
    if key == "trade":
        sites = [(-1, -2), (0, -4), (1, -5)]
        clearance = 1.5
    radius = state["radius"]
    obstacles = [(row["x"], row["y"], row["z"]) for row in state["entities"] + state["buildings"]
                 if row.get("entity") != state["entity"]]
    for x, z in sites:
        # 地表传送接收方向向量。用弦长保守筛选，再由宿主校验实际碰撞。
        distance = math.hypot(x, z)
        arc = distance / radius
        scale = math.sin(arc) / distance
        point = x * scale, math.cos(arc), z * scale
        if all(math.dist(point, other) * radius >= clearance for other in obstacles):
            return dict(zip("xyz", point))
    raise ValueError("附近没有合适的空地，请切换地表分线后再试")


def request(session, data):
    if data == {}:
        return {"scenarios": [{"id": key, "title": title, "description": description}
                              for key, (title, description) in PRESETS.items()]}
    if not isinstance(data, dict) or data.keys() != {"id", "player"}:
        raise ValueError("请指定预设和在线玩家")
    key, player = data["id"], data["player"]
    if not isinstance(key, str) or key not in PRESETS:
        raise ValueError("未知调试预设")
    if type(player) is not int or not 0 < player <= 2**53 - 1:
        raise ValueError("请选择在线玩家")
    done = []

    def run(step, action, **args):
        result = session.debug(dict(action=action, player=player, **args))
        if step:
            done.append(step)
        return result

    try:
        state = run("", "inspect")
        if key == "equipment":
            run("发放木盾", "give", definition="nautilus_shield", count=1)
            run("发放头盔", "give", definition="nautilus_helmet", count=1)
            return {"message": "木盾和头盔已放入背包。"}

        # 只使用宿主列出的公共实例。星球入口会自动分线，无法保证会合。
        kind = 1 if key == "space" else 0
        lines = sorted(row["instance"] for row in state["destinations"]
                       if row["kind"] == kind and row["instance"])
        if key == "combat":
            occupied = {row["instance"] for row in state["players"] if row["player"] != player}
            lines = [line for line in reversed(lines) if line not in occupied]
        if key in ("space", "combat", "multiplayer") or state["kind"] != kind:
            if not lines:
                raise ValueError("没有可用的太空实例" if kind else "没有符合条件的公共地表分线")
            if state["instance"] != lines[0]:
                run(f"进入实例 {lines[0]}", "teleport", instance=lines[0])
                state = run("", "inspect")
        if key == "space":
            return {"message": f"当前位于太空实例 {state['instance']}。"}
        if key == "multiplayer":
            return {"message": f"当前位于公共分线 {state['instance']}。其他玩家运行同一预设即可会合。"}

        run("传送到地表落点", "teleport", **landing(state, key))
        if key == "trade":
            run("发放浆果", "give", definition="nautilus_berry", count=2)
            run("发放金币", "gold", count=10)
            return {"message": "已到营地附近，获得 10 枚金币和 2 颗浆果。可打开商店试买卖。"}
        if key == "production":
            run("发放灵田套件", "give", definition="nautilus_farmland", count=1)
            run("发放种子", "give", definition="nautilus_seed", count=1)
            building = run("建造灵田", "build", kind=4)["building"]
            run("开始种植", "production", building=building, start=True)
            run("完成种植", "production", building=building, start=False)
            return {"message": f"私人灵田 {building} 已完成种植，可在设施旁领取产物。"}
        if key == "combat":
            scene = run("", "inspect")
            if scene["instance"] != state["instance"] or any(
                row["instance"] == scene["instance"] and row["player"] != player for row in scene["players"]
            ):
                raise ValueError("分线已改变或有其他玩家进入，请重新运行预设")
            run("恢复生命", "health", hp=scene["attributes"]["max_health"])
            actor = run("生成壳角兽", "spawn", definition="nautilus_beast")["entity"]
            return {"message": f"已恢复生命，附近生成了壳角兽 {actor}。"}
        return {"message": "已到出生区附近的开阔地。"}
    except (ValueError, OSError) as exc:
        progress = "已完成" + "、".join(done) + "，这些步骤不会撤销。" if done else ""
        raise ValueError(f"{progress}{exc}") from exc
