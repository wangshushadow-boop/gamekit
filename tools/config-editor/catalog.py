"""编辑器的目录名称和生效提示。最终能否提交由业务装配或运行时校验决定。"""
from pathlib import PurePosixPath


CLIENTS = {"input_defaults.yaml", "input_behavior.yaml", "render_performance.yaml",
           "combat_feedback.yaml", "movement_visual.yaml", "config/presentation.yaml",
           "config/input.yaml", "threejs/camera.yaml"}

GROUPS = {
    "abilities": "动作与能力", "actors": "角色", "behaviors": "行为",
    "buildings": "建筑", "items": "物品与装备", "loot": "奖励",
    "planets": "星球", "quests": "任务", "recipes": "配方", "spawns": "出生组",
}
NAMES = {
    "activities": "场景与分线", "battle": "战斗规则", "behavior": "行为与交互",
    "community": "领地与组织", "industry": "建造与生产", "items": "背包与初始物资",
    "motion": "移动与物理", "progression": "默认玩家", "runtime": "运行与同步",
    "trade": "经济与交易", "world": "世界生成", "input": "网页默认按键",
    "presentation": "资源与外观", "actions": "招式", "innate": "天生能力",
    "movesets": "动作集", "weapons": "装备能力", "bosses": "首领", "monsters": "怪物与动物",
    "npcs": "非玩家角色", "players": "玩家与角色基类", "profiles": "行为模板",
    "buildings": "建筑与设施", "equipment": "穿戴规则", "gear": "装备目录",
    "inventory": "物品目录", "loot": "奖励表", "climates": "气候", "ecosystems": "生态",
    "terrain": "地形", "types": "星球类型", "quests": "探索任务", "recipes": "制作配方",
    "spawns": "角色生成", "input_defaults": "桌面默认按键", "input_behavior": "输入行为",
    "render_performance": "渲染与性能", "movement_visual": "移动表现",
    "combat_feedback": "战斗反馈", "camera": "镜头与远景",
}


def timing(key, field=""):
    name = PurePosixPath(key).stem
    part = field.split(".")[-1]
    if part == "schema_version":
        return "固定版本"
    if name == "presentation" and (field.startswith("assets.scene_assets") or
            part == "asset_id" or ".animations" in field or ".rig." in field and "grip" not in field):
        return "重新构建"
    if name == "activities" or field.startswith("universe.") and name == "world":
        return "重建世界"
    if name == "types" and part == "weight":
        return "重建世界"
    if name == "movement_visual" and part == "jump_prepare_clip":
        return "重新构建"
    if key.startswith("config/definitions/") and (field == "definitions" or
            part in {"id", "extends", "abstract", "algorithm", "role", "appearance"}):
        return "重建会话"
    if name in {"terrain", "ecosystems", "spawns", "types", "progression"} or (
            field.startswith(("economy.defaults.", "inventory.defaults.starter", "environment.")) or
            part in {"starter", "starter_equip"}):
        return "下次生成"
    if name in {"actions", "weapons", "movesets", "innate", "battle"}:
        return "战斗空闲时"
    if name == "recipes":
        return "下次生产"
    if not field and (name in {"world", "presentation", "movement_visual", "items", "trade"} or
                      key.startswith("config/definitions/")):
        return "按字段生效"
    return "实时生效"


def describe(key):
    path = PurePosixPath(key)
    if key == "config/presentation.yaml":
        group = "客户端 · 共用"
    elif key in {"config/input.yaml", "threejs/camera.yaml"}:
        group = "客户端 · Three.js"
    elif key in CLIENTS:
        group = "客户端 · Godot"
    elif key.startswith("config/definitions/"):
        group = "对象定义 · " + GROUPS.get(path.parent.name, path.parent.name)
    else:
        group = "游戏规则"
    return dict(title=NAMES.get(path.stem, path.stem), group=group, timing=timing(key))
